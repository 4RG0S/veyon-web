/*
 * ScreenshotFeaturePlugin.cpp - implementation of ScreenshotFeaturePlugin class
 *
 * Copyright (c) 2017-2026 Tobias Junghans <tobydox@veyon.io>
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

#include <QEventLoop>
#include <QMessageBox>
#include <QTimer>

#include "ScreenshotFeaturePlugin.h"
#include "ComputerControlInterface.h"
#include "VeyonMasterInterface.h"
#include "Screenshot.h"


ScreenshotFeaturePlugin::ScreenshotFeaturePlugin( QObject* parent ) :
	QObject( parent ),
	m_screenshotFeature( Feature( QStringLiteral( "Screenshot" ),
								  Feature::Flag::Action | Feature::Flag::Master | Feature::Flag::ReportControlFailure,
								  Feature::Uid( "d5ee3aac-2a87-4d05-b827-0c20344490bd" ),
								  Feature::Uid(),
								  tr( "Screenshot" ), {},
								  tr( "Use this function to take a screenshot of selected computers." ),
								  QStringLiteral(":/screenshot/camera-photo.png") ) ),
	m_features( { m_screenshotFeature } )
{
}



const FeatureList &ScreenshotFeaturePlugin::featureList() const
{
	return m_features;
}



bool ScreenshotFeaturePlugin::controlFeature( Feature::Uid featureUid,
											 Operation operation, const QVariantMap& arguments,
											 const ComputerControlInterfaceList& computerControlInterfaces )
{
	Q_UNUSED(arguments)

	return hasFeature( featureUid ) && operation == Operation::Start && computerControlInterfaces.isEmpty() == false &&
			takeScreenshots( computerControlInterfaces ) == computerControlInterfaces.size();
}



qsizetype ScreenshotFeaturePlugin::takeScreenshots( const ComputerControlInterfaceList& computers )
{
	qsizetype saved = 0;
	for( const auto& controlInterface : computers )
	{
		if( VeyonCore::component() == VeyonCore::Component::CLI && controlInterface->hasValidFramebuffer() == false )
		{
			// The CLI can request a screenshot before the first framebuffer arrives.
			static constexpr int FramebufferWaitTimeout = 10 * 1000;
			QEventLoop eventLoop;
			QTimer::singleShot( FramebufferWaitTimeout, &eventLoop, &QEventLoop::quit );
			connect( controlInterface.data(), &ComputerControlInterface::framebufferUpdated, &eventLoop, [&] {
				if( controlInterface->hasValidFramebuffer() )
				{
					eventLoop.quit();
				}
			} );
			if( !controlInterface->hasValidFramebuffer() )
			{
				eventLoop.exec();
			}
		}
		if( Screenshot().take( controlInterface ) )
		{
			++saved;
		}
	}
	return saved;
}



bool ScreenshotFeaturePlugin::startFeature( VeyonMasterInterface& master, const Feature& feature,
											const ComputerControlInterfaceList& computerControlInterfaces )
{
	if( feature != m_screenshotFeature || computerControlInterfaces.isEmpty() )
	{
		return false;
	}
	const auto saved = takeScreenshots( computerControlInterfaces );
	const auto message = tr( "Saved %1 of %2 screenshots." ).arg( saved ).arg( computerControlInterfaces.size() );
	if( saved == computerControlInterfaces.size() )
	{
		QMessageBox::information( master.mainWindow(), feature.displayName(), message );
	}
	else
	{
		QMessageBox::warning( master.mainWindow(), feature.displayName(), message );
	}
	return true;
}
