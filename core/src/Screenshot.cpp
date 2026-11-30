/*
 *  Screenshot.cpp - class representing a screenshot
 *
 *  Copyright (c) 2010-2026 Tobias Junghans <tobydox@veyon.io>
 *
 *  This file is part of Veyon - https://veyon.io
 *
 *  This is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This software is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this software; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307,
 *  USA.
 */

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMetaEnum>
#include <QPainter>
#include <QRegularExpression>
#include <QUuid>

#include "Screenshot.h"
#include "VeyonConfiguration.h"
#include "Computer.h"
#include "ComputerControlInterface.h"
#include "Filesystem.h"
#include "PlatformFilesystemFunctions.h"

Screenshot::Screenshot( const QString &fileName, QObject* parent ) :
	QObject( parent ),
	m_fileName( fileName ),
	m_image()
{
	if( !m_fileName.isEmpty() && QFileInfo( m_fileName ).isFile() )
	{
		m_image.load( m_fileName );
	}
}



bool Screenshot::take( const ComputerControlInterface::Pointer& computerControlInterface )
{
	m_fileName.clear();
	m_image = computerControlInterface->framebuffer();
	const auto host = computerControlInterface->computer().hostName();
	if( m_image.isNull() || computerControlInterface->hasValidFramebuffer() == false )
	{
		vWarning() << "Could not take a screenshot: no framebuffer for" << host;
		return false;
	}

	const auto dir = VeyonCore::filesystem().screenshotDirectoryPath();
	if( VeyonCore::filesystem().ensurePathExists( dir ) == false )
	{
		const auto msg = tr( "Could not take a screenshot as directory %1 doesn't exist and couldn't be created." ).arg( dir );
		vCritical() << msg.toUtf8().constData();
		return false;
	}

	auto userLogin = computerControlInterface->userLoginName();
	if( userLogin.isEmpty() )
	{
		userLogin = tr( "unknown" );
	}
	auto user = userLogin;
	if( computerControlInterface->userFullName().isEmpty() == false )
	{
		user = QStringLiteral( "%1 (%2)" ).arg( userLogin, computerControlInterface->userFullName() );
	}

	const auto now = QDateTime::currentDateTime();
	const auto date = now.date();
	const auto time = now.time();
	const auto dateText = date.toString( Qt::ISODate );
	const auto timeText = time.toString( Qt::ISODate );

	if( qobject_cast<QGuiApplication*>( QCoreApplication::instance() ) )
	{
		const auto caption = QStringLiteral( "%1@%2 %3 %4" ).arg( user, host, dateText, timeText );
		const QPixmap icon( QStringLiteral( ":/core/icon16.png" ) );
		QPainter painter( &m_image );
		auto font = painter.font();
		font.setPointSize( 14 );
		font.setBold( true );
		painter.setFont( font );

		const QFontMetrics fontMetrics( painter.font() );
		const auto captionWidth = fontMetrics.horizontalAdvance( caption );
		const auto captionHeight = fontMetrics.boundingRect( caption ).height();
		constexpr auto Margin = 14;
		constexpr auto Padding = 7;
		const QRect rect{ Margin, m_image.height() - Margin - 2 * Padding - captionHeight,
						 4 * Padding + captionWidth + icon.width(), 2 * Padding + captionHeight };
		painter.fillRect( rect, QColor( 255, 255, 255, 160 ) );
		painter.drawPixmap( rect.x() + Padding + 1, rect.y() + ( rect.height() - icon.height() ) / 2, icon );
		painter.drawText( rect.x() + 3 * Padding + icon.width(), rect.y() + Padding + fontMetrics.ascent(), caption );
	}

	m_image.setText( metaDataKey( MetaData::User ), user );
	m_image.setText( metaDataKey( MetaData::Host ), host );
	m_image.setText( metaDataKey( MetaData::Date ), dateText );
	m_image.setText( metaDataKey( MetaData::Time ), timeText );

	const auto fileName = QDir( dir ).filePath( constructFileName( userLogin, host, date, time ) );
	const auto temporaryName = QDir( dir ).filePath(
			QStringLiteral(".veyon-%1.tmp").arg( QUuid::createUuid().toString( QUuid::WithoutBraces ) ) );
	QFile outputFile( temporaryName );
	if( VeyonCore::platform().filesystemFunctions().openFileSafely(
			&outputFile, QFile::WriteOnly | QFile::NewOnly, QFile::ReadOwner | QFile::WriteOwner ) == false )
	{
		const auto msg = tr( "Could not open screenshot file %1 for writing." ).arg( fileName );
		vCritical() << msg.toUtf8().constData();
		return false;
	}

	if( m_image.save( &outputFile, "PNG", 50 ) == false || outputFile.flush() == false )
	{
		vCritical() << "Could not write screenshot" << fileName << outputFile.errorString();
		outputFile.remove();
		return false;
	}

	outputFile.close();
	if( outputFile.rename( fileName ) == false )
	{
		vCritical() << "Could not save screenshot" << fileName << outputFile.errorString();
		outputFile.remove();
		return false;
	}

	m_fileName = fileName;
	Q_EMIT VeyonCore::filesystem().screenshotDirectoryModified();
	return true;
}



QString Screenshot::constructFileName( const QString& user, const QString& hostAddress,
									   QDate date, QTime time )
{
	static const QRegularExpression nonAllowedCharsRX{QStringLiteral("[^a-z0-9.]")};
	static const QRegularExpression unsafeHostCharsRX{QStringLiteral("[^a-zA-Z0-9.:-]")};
	const auto userSimplified = VeyonCore::stripDomain(user).toLower().remove(nonAllowedCharsRX);

	return QStringLiteral( "%1_%2_%3_%4.png" ).arg( userSimplified,
													QString( hostAddress ).replace( unsafeHostCharsRX, QStringLiteral("-") ),
													date.toString( Qt::ISODate ),
													time.toString( Qt::ISODateWithMs ) ).
			replace( QLatin1Char(':'), QLatin1Char('-') );
}



QString Screenshot::user() const
{
	return property( metaDataKey( MetaData::User ), 0 );
}



QString Screenshot::host() const
{
	return property( metaDataKey( MetaData::Host ), 1 );
}



QString Screenshot::date() const
{
	return QLocale::system().toString(QDate::fromString(property(metaDataKey(MetaData::Date), 2), Qt::ISODate), // Flawfinder: ignore
									  QLocale::ShortFormat);
}



QString Screenshot::time() const
{
	return property( metaDataKey( MetaData::Time ), 3 ).section( QLatin1Char('.'), 0, 0 ).replace( QLatin1Char('-'), QLatin1Char(':') );
}



QString Screenshot::metaDataKey( MetaData key )
{
	return QLatin1String( QMetaEnum::fromType<MetaData>().valueToKey( static_cast<int>( key ) ) );
}



QString Screenshot::property( const QString& key, int section ) const
{
	const auto embeddedProperty = m_image.text( key );
	if( embeddedProperty.isEmpty() )
	{
		return fileNameSection( section );
	}

	return embeddedProperty;
}



QString Screenshot::fileNameSection( int n ) const
{
	return QFileInfo( fileName() ).fileName().section( QLatin1Char('_'), n, n );
}
