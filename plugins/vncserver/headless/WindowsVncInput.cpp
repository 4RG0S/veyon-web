/*
 * WindowsVncInput.cpp - desktop input for the Windows headless VNC server
 *
 * Copyright (c) 2026 CHECK NODE contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "WindowsVncInput.h"

#include <algorithm>
#include <array>
#include <utility>

#define XK_KOREAN
#include <rfb/keysym.h>
#undef XK_KOREAN
#include <rfb/rfbproto.h>


namespace
{

constexpr int HeldMouseButtons = rfbButton1Mask | rfbButton2Mask | rfbButton3Mask;
constexpr int SupportedMouseButtons = HeldMouseButtons | rfbButton4Mask | rfbButton5Mask;
constexpr int MaximumPressedKeys = 64;

LONG absoluteCoordinate( int position, int extent )
{
	const auto lastPixel = extent - 1;
	return lastPixel > 0 ? static_cast<LONG>( qint64( std::clamp( position, 0, lastPixel ) ) * 65535 / lastPixel ) : 0;
}


DWORD mouseButtonChanges( int previous, int current )
{
	const auto down = current & ~previous;
	const auto up = previous & ~current;
	return ( ( down & rfbButton1Mask ) ? MOUSEEVENTF_LEFTDOWN : 0 ) |
		   ( ( up & rfbButton1Mask ) ? MOUSEEVENTF_LEFTUP : 0 ) |
		   ( ( down & rfbButton2Mask ) ? MOUSEEVENTF_MIDDLEDOWN : 0 ) |
		   ( ( up & rfbButton2Mask ) ? MOUSEEVENTF_MIDDLEUP : 0 ) |
		   ( ( down & rfbButton3Mask ) ? MOUSEEVENTF_RIGHTDOWN : 0 ) |
		   ( ( up & rfbButton3Mask ) ? MOUSEEVENTF_RIGHTUP : 0 );
}

} // namespace


WindowsVncInput::WindowsVncInput( SubmitInput submitInput ) :
	m_submitInput( submitInput )
{
}


WindowsVncInput::Key WindowsVncInput::translateKey( quint32 keySym ) const
{
	constexpr auto Extended = KEYEVENTF_EXTENDEDKEY;
	switch( keySym )
	{
	case XK_BackSpace: return { VK_BACK };
	case XK_Tab:
	case XK_KP_Tab:
	case XK_ISO_Left_Tab: return { VK_TAB };
	case XK_KP_Space: return { VK_SPACE };
	case XK_Return: return { VK_RETURN };
	case XK_KP_Enter: return { VK_RETURN, Extended };
	case XK_Clear: return { VK_CLEAR };
	case XK_Pause: return { VK_PAUSE };
	case XK_Escape: return { VK_ESCAPE };
	case XK_Home: return { VK_HOME, Extended };
	case XK_End: return { VK_END, Extended };
	case XK_Left: return { VK_LEFT, Extended };
	case XK_Up: return { VK_UP, Extended };
	case XK_Right: return { VK_RIGHT, Extended };
	case XK_Down: return { VK_DOWN, Extended };
	case XK_Page_Up: return { VK_PRIOR, Extended };
	case XK_Page_Down: return { VK_NEXT, Extended };
	case XK_Insert: return { VK_INSERT, Extended };
	case XK_Delete: return { VK_DELETE, Extended };
	case XK_Print: return { VK_SNAPSHOT, Extended };
	case XK_Menu: return { VK_APPS, Extended };
	case XK_Help: return { VK_HELP };
	case XK_Shift_L: return { VK_LSHIFT };
	case XK_Shift_R: return { VK_RSHIFT };
	case XK_Control_L: return { VK_LCONTROL };
	case XK_Control_R: return { VK_RCONTROL, Extended };
	case XK_Caps_Lock: return { VK_CAPITAL };
	case XK_Alt_L: return { VK_LMENU };
	case XK_Alt_R:
	case XK_ISO_Level3_Shift: return { VK_RMENU, Extended };
	case XK_Meta_L:
	case XK_Super_L: return { VK_LWIN, Extended };
	case XK_Meta_R:
	case XK_Super_R: return { VK_RWIN, Extended };
	case XK_Num_Lock: return { VK_NUMLOCK, Extended };
	case XK_Scroll_Lock: return { VK_SCROLL };
	case XK_KP_Multiply: return { VK_MULTIPLY };
	case XK_KP_Add: return { VK_ADD };
	case XK_KP_Subtract: return { VK_SUBTRACT };
	case XK_KP_Decimal: return { VK_DECIMAL };
	case XK_KP_Divide: return { VK_DIVIDE, Extended };
	case XK_KP_Home: return { VK_HOME };
	case XK_KP_End: return { VK_END };
	case XK_KP_Left: return { VK_LEFT };
	case XK_KP_Up: return { VK_UP };
	case XK_KP_Right: return { VK_RIGHT };
	case XK_KP_Down: return { VK_DOWN };
	case XK_KP_Page_Up: return { VK_PRIOR };
	case XK_KP_Page_Down: return { VK_NEXT };
	case XK_KP_Begin: return { VK_CLEAR };
	case XK_KP_Insert: return { VK_INSERT };
	case XK_KP_Delete: return { VK_DELETE };
	case XK_Hangul: return { VK_HANGUL };
	case XK_Hangul_Hanja: return { VK_HANJA };
	default: break;
	}

	if( keySym >= XK_F1 && keySym <= XK_F24 )
	{
		return { WORD( VK_F1 + keySym - XK_F1 ) };
	}
	if( keySym >= XK_KP_0 && keySym <= XK_KP_9 )
	{
		return { WORD( VK_NUMPAD0 + keySym - XK_KP_0 ) };
	}

	const auto character = ( keySym >> 24 ) == 1 ? keySym & 0x00ffffff : keySym;
	if( ( keySym > 0xff && ( keySym >> 24 ) != 1 ) || character < 0x20 || character > 0x10ffff ||
		( character >= 0x7f && character < 0xa0 ) || ( character >= 0xd800 && character <= 0xdfff ) )
	{
		return {};
	}

	if( character <= 0xffff )
	{
		const auto layout = GetKeyboardLayout( GetWindowThreadProcessId( GetForegroundWindow(), nullptr ) );
		const auto mapping = VkKeyScanExW( WCHAR( character ), layout );
		const bool shift = m_pressedKeys.contains( XK_Shift_L ) || m_pressedKeys.contains( XK_Shift_R );
		const bool shortcut = m_pressedKeys.contains( XK_Control_L ) || m_pressedKeys.contains( XK_Control_R ) ||
			m_pressedKeys.contains( XK_Alt_L ) || m_pressedKeys.contains( XK_Alt_R ) ||
			m_pressedKeys.contains( XK_Meta_L ) || m_pressedKeys.contains( XK_Meta_R ) ||
			m_pressedKeys.contains( XK_Super_L ) || m_pressedKeys.contains( XK_Super_R );
		if( mapping != -1 && ( shortcut || HIBYTE( mapping ) == int( shift ) ) )
		{
			return { LOBYTE( mapping ) };
		}
	}
	return { 0, KEYEVENTF_UNICODE, character };
}


bool WindowsVncInput::sendKey( const Key& key, bool down )
{
	std::array<INPUT, 2> events{};
	const auto setEvent = [&]( INPUT& event, WORD scan ) {
		event.type = INPUT_KEYBOARD;
		event.ki.wVk = key.virtualKey;
		event.ki.wScan = scan;
		event.ki.dwFlags = key.flags | ( down ? 0 : KEYEVENTF_KEYUP );
	};
	UINT count = 1;
	if( key.character > 0xffff )
	{
		const auto code = key.character - 0x10000;
		setEvent( events[0], WORD( 0xd800 + ( code >> 10 ) ) );
		setEvent( events[1], WORD( 0xdc00 + ( code & 0x3ff ) ) );
		count = 2;
	}
	else
	{
		setEvent( events[0], WORD( key.character ) );
	}
	return m_submitInput( count, events.data(), sizeof( INPUT ) ) != 0;
}


void WindowsVncInput::keyEvent( const void* client, bool down, quint32 keySym )
{
	if( m_owner && m_owner != client )
	{
		return;
	}

	const auto previous = m_pressedKeys.constFind( keySym );
	if( previous != m_pressedKeys.cend() )
	{
		if( sendKey( previous.value(), down ) && down == false )
		{
			m_pressedKeys.remove( keySym );
			releaseOwnerIfIdle();
		}
	}
	else if( down && m_pressedKeys.size() < MaximumPressedKeys )
	{
		const auto key = translateKey( keySym );
		if( ( key.virtualKey != 0 || key.character != 0 ) && sendKey( key, true ) )
		{
			m_owner = client;
			m_pressedKeys.insert( keySym, key );
		}
	}
}


void WindowsVncInput::pointerEvent( const void* client, int buttons, int x, int y, QSize screenSize )
{
	if( ( m_owner && m_owner != client ) || screenSize.isEmpty() )
	{
		return;
	}

	buttons &= SupportedMouseButtons;
	std::array<INPUT, 2> events{};
	events[0].type = INPUT_MOUSE;
	events[0].mi.dx = absoluteCoordinate( x, screenSize.width() );
	events[0].mi.dy = absoluteCoordinate( y, screenSize.height() );
	events[0].mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | mouseButtonChanges( m_buttons, buttons );

	const auto pressed = buttons & ~m_buttons;
	const auto wheel = ( ( pressed & rfbButton4Mask ) != 0 ) - ( ( pressed & rfbButton5Mask ) != 0 );
	if( wheel )
	{
		events[1].type = INPUT_MOUSE;
		events[1].mi.dwFlags = MOUSEEVENTF_WHEEL;
		events[1].mi.mouseData = static_cast<DWORD>( wheel * WHEEL_DELTA );
	}
	const auto sent = m_submitInput( wheel ? 2 : 1, events.data(), sizeof( INPUT ) );
	if( sent )
	{
		m_owner = client;
		m_buttons = wheel && sent == 1 ? buttons & HeldMouseButtons : buttons;
		releaseOwnerIfIdle();
	}
}


void WindowsVncInput::releaseKeys( const void* client )
{
	if( m_owner != client )
	{
		return;
	}
	for( const auto& key : std::as_const( m_pressedKeys ) )
	{
		sendKey( key, false );
	}
	m_pressedKeys.clear();
	releaseOwnerIfIdle();
}


void WindowsVncInput::releaseClient( const void* client )
{
	if( m_owner != client )
	{
		return;
	}
	releaseKeys( client );
	const auto released = mouseButtonChanges( m_buttons, 0 );
	if( released )
	{
		INPUT event{};
		event.type = INPUT_MOUSE;
		event.mi.dwFlags = released;
		m_submitInput( 1, &event, sizeof( INPUT ) );
	}
	m_buttons = 0;
	releaseOwnerIfIdle();
}


void WindowsVncInput::releaseOwnerIfIdle()
{
	// Keep input from different controllers separate while one holds a key or button.
	if( m_pressedKeys.isEmpty() && m_buttons == 0 )
	{
		m_owner = nullptr;
	}
}
