/*
 * HeadlessVncServer.cpp - implementation of HeadlessVncServer class
 *
 * Copyright (c) 2020-2026 Tobias Junghans <tobydox@veyon.io>
 *
 * This file is part of Veyon - https://veyon.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 59 Temple Place - Suite 330,
 * Boston, MA 02111-1307, USA.
 *
 */

extern "C" {
#include "rfb/rfb.h"
}

#include <algorithm>
#include <array>
#include <cstdio>
#include <utility>

#include <QImage>
#include <QThread>

#include "HeadlessVncServer.h"
#include "VeyonConfiguration.h"
#include "VncClientProtocol.h"

#ifdef Q_OS_WIN
#include <cstring>
#include "FeatureManager.h"
#include "ScreenCapture.h"
#include "WindowsVncInput.h"
#endif


struct HeadlessVncScreen
{
	rfbScreenInfoPtr rfbScreen{nullptr};
	VncServerPluginInterface::Password password;
	QImage framebuffer;
#ifdef Q_OS_WIN
	QImage previousFrame;   // last frame sent, for damage tracking
	ScreenCapture capture;
	WindowsVncInput input;
	bool acceptsInput{};
#endif

};


HeadlessVncServer::HeadlessVncServer( QObject* parent ) :
	QObject( parent ),
	m_configuration( &VeyonCore::config() )
{
}



void HeadlessVncServer::prepareServer()
{
	m_backgroundColor = m_configuration.backgroundColor();
#ifdef Q_OS_WIN
	const auto disabled = VeyonCore::config().disabledFeatures();
	const auto& features = VeyonCore::featureManager().features();
	const auto remoteControl = std::find_if( features.cbegin(), features.cend(), []( const Feature& feature ) {
		return feature.name() == QStringLiteral("RemoteControl");
	} );
	m_acceptsInput = remoteControl != features.cend() &&
		std::none_of( disabled.cbegin(), disabled.cend(), [&]( const QString& uid ) { return QUuid{uid} == remoteControl->uid(); } );
#endif
}



bool HeadlessVncServer::runServer( int serverPort, const Password& password )
{
	if (VeyonCore::isDebugging())
	{
		rfbLog = rfbLogDebug;
		rfbErr = rfbLogDebug;
	}
	else
	{
		rfbLog = rfbLogNone;
		rfbErr = rfbLogNone;
	}

	HeadlessVncScreen screen;

	if( initScreen( &screen ) == false ||
		initVncServer( serverPort, password, &screen ) == false )
	{
		return false;
	}

	while( QThread::currentThread()->isInterruptionRequested() == false && rfbIsActive( screen.rfbScreen ) )
	{
		QThread::msleep( DefaultSleepTime );

#ifdef Q_OS_WIN
		const bool captured = handleScreenChanges( &screen );
		const auto previousState = m_captureState.exchange( captured ? CaptureState::Available : CaptureState::Failed );
		if( !captured )
		{
			screen.previousFrame = {};
			if( previousState != CaptureState::Failed )
			{
				vWarning() << "Windows screen capture unavailable";
			}
		}
		else if( previousState == CaptureState::Failed )
		{
			vInfo() << "Windows screen capture recovered";
		}
#endif

		rfbProcessEvents( screen.rfbScreen, 0 );
	}

	rfbShutdownServer( screen.rfbScreen, true );
	rfbScreenCleanup( screen.rfbScreen );

	return true;
}



bool HeadlessVncServer::initScreen( HeadlessVncScreen* screen )
{
#ifdef Q_OS_WIN
	// size the framebuffer to the real screen so we can mirror it
	const auto screenSize = screen->capture.screenSize();
	const bool validSize = screenSize.isEmpty() == false && screenSize.width() <= VncClientProtocol::MaximumFramebufferDimension &&
						   screenSize.height() <= VncClientProtocol::MaximumFramebufferDimension;
	const int width = validSize ? screenSize.width() : DefaultFramebufferWidth;
	const int height = validSize ? screenSize.height() : DefaultFramebufferHeight;
#else
	const int width = DefaultFramebufferWidth;
	const int height = DefaultFramebufferHeight;
#endif

	screen->framebuffer = QImage( width, height, QImage::Format_RGB32 );
	screen->framebuffer.fill( m_backgroundColor );

	return screen->framebuffer.isNull() == false;
}



#ifdef Q_OS_WIN
bool HeadlessVncServer::handleScreenChanges( HeadlessVncScreen* screen )
{
	const auto screenSize = screen->capture.screenSize();
	if( screenSize.isEmpty() || screenSize.width() > VncClientProtocol::MaximumFramebufferDimension ||
		screenSize.height() > VncClientProtocol::MaximumFramebufferDimension )
	{
		return false;
	}
	if( screenSize != screen->framebuffer.size() )
	{
		QImage framebuffer( screenSize, QImage::Format_RGB32 );
		if( framebuffer.isNull() ||
			screen->capture.grab( framebuffer.bits(), screenSize.width(), screenSize.height() ) == false )
		{
			return false;
		}
		replaceFramebuffer( screen, std::move( framebuffer ) );
		return true;
	}

	const int width = screen->framebuffer.width();
	const int height = screen->framebuffer.height();

	// grab the live desktop straight into the framebuffer memory
	if( screen->capture.grab( screen->framebuffer.bits(), width, height ) == false )
	{
		return false;
	}

	const auto& current = screen->framebuffer;
	auto& previous = screen->previousFrame;

	// Send the first captured frame in full.
	if( previous.size() != current.size() )
	{
		previous = current.copy();
		rfbMarkRectAsModified( screen->rfbScreen, 0, 0, width, height );
		return true;
	}

	// damage tracking: only mark runs of rows that actually changed, so a
	// mostly-static desktop re-encodes just the moving parts (real-time feel)
	const size_t bytesPerLine = static_cast<size_t>( width ) * 4;
	int runStart = -1;
	bool anyChange = false;

	for( int y = 0; y < height; ++y )
	{
		const bool rowChanged =
			std::memcmp( current.constScanLine( y ), previous.constScanLine( y ), bytesPerLine ) != 0;

		if( rowChanged && runStart < 0 )
		{
			runStart = y;
		}
		else if( rowChanged == false && runStart >= 0 )
		{
			rfbMarkRectAsModified( screen->rfbScreen, 0, runStart, width, y );
			runStart = -1;
			anyChange = true;
		}
	}
	if( runStart >= 0 )
	{
		rfbMarkRectAsModified( screen->rfbScreen, 0, runStart, width, height );
		anyChange = true;
	}

	if( anyChange )
	{
		previous = current.copy();
	}

	return true;
}


void HeadlessVncServer::replaceFramebuffer( HeadlessVncScreen* screen, QImage framebuffer )
{
	auto* rfbScreen = screen->rfbScreen;
	const auto format = rfbScreen->serverFormat;
	rfbNewFramebuffer( rfbScreen, reinterpret_cast<char*>( framebuffer.bits() ),
					   framebuffer.width(), framebuffer.height(), 8, 3, 4 );
	// LibVNCServer resets its pixel format on resize. GDI continues to emit BGRX.
	rfbScreen->serverFormat = format;
	auto iterator = rfbGetClientIterator( rfbScreen );
	while( auto client = rfbClientIteratorNext( iterator ) )
	{
		rfbScreen->setTranslateFunction( client );
		// Preserve the pending resize also for clients still negotiating their encodings.
		client->newFBSizePending = TRUE;
	}
	rfbReleaseClientIterator( iterator );
	screen->framebuffer = std::move( framebuffer );
	screen->previousFrame = screen->framebuffer.copy();
}
#endif



bool HeadlessVncServer::initVncServer( int serverPort, const VncServerPluginInterface::Password& password,
									  HeadlessVncScreen* screen )
{
	if( serverPort <= 0 || serverPort > 65535 || password.isEmpty() )
	{
		vCritical() << "Headless VNC requires a valid local port and a session password";
		return false;
	}

	auto rfbScreen = rfbGetScreen( nullptr, nullptr,
								   screen->framebuffer.width(), screen->framebuffer.height(),
								   8, 3, 4 );

	if( rfbScreen == nullptr )
	{
		return false;
	}

	screen->password = password;
	rfbScreen->desktopName = "VeyonVNC";
	rfbScreen->frameBuffer = reinterpret_cast<char *>( screen->framebuffer.bits() );
	rfbScreen->port = serverPort;
	// The proxy and demo server connect using IPv4 loopback.
	rfbScreen->ipv6port = 0;
	rfbScreen->listenInterface = htonl( INADDR_LOOPBACK );
	rfbScreen->authPasswdData = &screen->password;
	// Use the same RFB challenge implementation as the local proxy, independent of the OpenSSL legacy provider.
	rfbScreen->passwordCheck = []( rfbClientPtr client, const char* response, int length ) -> rfbBool {
		const auto& sessionPassword = *static_cast<const VncServerPluginInterface::Password*>( client->screen->authPasswdData );
		return VncClientProtocol::verifyChallengeResponse( client->authChallenge, response, length, sessionPassword ) ? TRUE : FALSE;
	};

	rfbScreen->serverFormat.redShift = 16;
	rfbScreen->serverFormat.greenShift = 8;
	rfbScreen->serverFormat.blueShift = 0;

	rfbScreen->serverFormat.redMax = 255;
	rfbScreen->serverFormat.greenMax = 255;
	rfbScreen->serverFormat.blueMax = 255;

	rfbScreen->serverFormat.trueColour = true;
	rfbScreen->serverFormat.bitsPerPixel = 32;

	rfbScreen->alwaysShared = true;
	rfbScreen->handleEventsEagerly = true;
	rfbScreen->deferUpdateTime = 5;

	rfbScreen->screenData = screen;

	rfbScreen->cursor = nullptr;

	rfbInitServer( rfbScreen );
	if( rfbScreen->listenSock == RFB_INVALID_SOCKET )
	{
		vCritical() << "Headless VNC could not listen on loopback";
		rfbShutdownServer( rfbScreen, true );
		rfbScreenCleanup( rfbScreen );
		return false;
	}

#ifdef Q_OS_WIN
	screen->acceptsInput = m_acceptsInput;

	rfbScreen->kbdAddEvent = []( rfbBool down, rfbKeySym key, rfbClientPtr client ) {
		static_cast<HeadlessVncScreen*>( client->screen->screenData )->input.keyEvent( client, down, key );
	};
	rfbScreen->ptrAddEvent = []( int buttons, int x, int y, rfbClientPtr client ) {
		auto* screen = static_cast<HeadlessVncScreen*>( client->screen->screenData );
		screen->input.pointerEvent( client, buttons, x, y, screen->capture.screenSize() );
		rfbDefaultPtrAddEvent( buttons, x, y, client );
	};
	rfbScreen->kbdReleaseAllKeys = []( rfbClientPtr client ) {
		static_cast<HeadlessVncScreen*>( client->screen->screenData )->input.releaseKeys( client );
	};
	rfbScreen->newClientHook = []( rfbClientPtr client ) {
		const auto* screen = static_cast<HeadlessVncScreen*>( client->screen->screenData );
		client->viewOnly = screen->acceptsInput ? FALSE : TRUE;
		client->clientGoneHook = []( rfbClientPtr disconnected ) {
			static_cast<HeadlessVncScreen*>( disconnected->screen->screenData )->input.releaseClient( disconnected );
		};
		return RFB_CLIENT_ACCEPT;
	};
#endif

	rfbMarkRectAsModified( rfbScreen, 0, 0, rfbScreen->width, rfbScreen->height );

	screen->rfbScreen = rfbScreen;

	return true;
}



void HeadlessVncServer::rfbLogDebug(const char* format, ...)
{
	va_list args;
	va_start(args, format);

	static constexpr int MaxMessageLength = 256;
	std::array<char, MaxMessageLength> message;

	std::vsnprintf(message.data(), message.size(), format, args); // Flawfinder: ignore

	va_end(args);

	vDebug() << message.data();
}



void HeadlessVncServer::rfbLogNone(const char* format, ...)
{
	Q_UNUSED(format);
}


IMPLEMENT_CONFIG_PROXY(HeadlessVncConfiguration)
