/*
 * AccessBlockFeaturePlugin.cpp - implementation of AccessBlockFeaturePlugin class
 *
 * Copyright (c) 2026 hsminu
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

#include <QMessageBox>

#include "AccessBlockFeaturePlugin.h"
#include "AccessBlockApplyDialog.h"
#include "AccessBlockGroupSettings.h"
#include "AccessBlockGroupsDialog.h"
#include "ComputerControlInterface.h"
#include "VeyonMasterInterface.h"
#include "VeyonServerInterface.h"


namespace
{
bool hasValidRuleList( const QVariantMap& arguments, const QString& key )
{
	const auto it = arguments.constFind( key );
	if( it == arguments.constEnd() || it->userType() == QMetaType::QStringList )
	{
		return true;
	}
	if( it->userType() != QMetaType::QVariantList )
	{
		return false;
	}
	for( const auto& rule : it->toList() )
	{
		if( rule.userType() != QMetaType::QString )
		{
			return false;
		}
	}
	return true;
}
}


AccessBlockFeaturePlugin::AccessBlockFeaturePlugin( QObject* parent ) :
	QObject( parent ),
	m_configuration( &VeyonCore::config() ),
	m_accessBlockFeature( QStringLiteral( "AccessBlock" ),
						  Feature::Flag::Action | Feature::Flag::AllComponents |
						  Feature::Flag::KeepActiveOnModeChange | Feature::Flag::ReportControlFailure,
						  AccessBlockProtocol::legacyFeatureUid(),
						  Feature::Uid(),
						  tr( "Block access" ), {},
						  tr( "Choose a block group for the selected computers." ) ),
	m_accessBlockGroupsFeature( QStringLiteral("AccessBlockGroups"), Feature::Flag::Action | Feature::Flag::Master,
								Feature::Uid{ QStringLiteral("1ee8cff3-96c6-42a6-a634-3fe686a31e97") }, Feature::Uid(),
								tr("Block groups"), {}, tr("Edit common rules and block groups."),
								QStringLiteral(":/core/document-edit.png") ),
	m_accessBlockV2Feature( QStringLiteral( "AccessBlockPolicyV2" ),
							Feature::Flag::Meta | Feature::Flag::AllComponents,
							AccessBlockProtocol::policyV2FeatureUid(),
							Feature::Uid(), {}, {}, {} ),
	m_features( { m_accessBlockFeature, m_accessBlockGroupsFeature, m_accessBlockV2Feature } )
{
}



bool AccessBlockFeaturePlugin::startFeature( VeyonMasterInterface& master, const Feature& feature,
											 const ComputerControlInterfaceList& )
{
	if( feature == m_accessBlockGroupsFeature )
	{
		AccessBlockUserConfiguration userConfig( master.userConfigurationObject() );
		AccessBlockGroupsDialog dialog( userConfig.groupSettings(), m_configuration.blockedUrls(),
									m_configuration.blockedApps(), master.mainWindow() );
		if( dialog.exec() == QDialog::Accepted )
		{
			userConfig.setGroupSettings( dialog.settings() );
			userConfig.flushStore();
		}
		return true;
	}
	if( feature == m_accessBlockFeature )
	{
		showBlockDialog( master );
		return true;
	}
	return false;
}



void AccessBlockFeaturePlugin::showBlockDialog( VeyonMasterInterface& master )
{
	auto selectedComputers = master.selectedComputerControlInterfaces();
	selectedComputers.removeAll( {} );
	if( selectedComputers.isEmpty() )
	{
		QMessageBox::information( master.mainWindow(), tr("Block access"), tr("Select one or more computers first.") );
		return;
	}

	AccessBlockUserConfiguration userConfig( master.userConfigurationObject() );
	AccessBlockGroupSettings settings( userConfig.groupSettings() );
	AccessBlockApplyDialog dialog( settings, settings.commonUrls( m_configuration.blockedUrls() ),
								   settings.commonApps( m_configuration.blockedApps() ),
								   selectedComputers, master.mainWindow() );
	const auto result = dialog.exec();
	if( result == QDialog::Rejected )
	{
		return;
	}

	ComputerControlInterfaceList connectedComputers;
	for( const auto& computer : selectedComputers )
	{
		if( computer->state() == ComputerControlInterface::State::Connected )
		{
			connectedComputers.append( computer );
		}
	}
	if( connectedComputers.isEmpty() )
	{
		QMessageBox::information( master.mainWindow(), tr("Block access"), tr("All selected computers are offline.") );
		return;
	}
	if( result == AccessBlockApplyDialog::Unblock )
	{
		const QString groupName;
		sendBlockRequest( {}, {}, connectedComputers, &groupName );
		return;
	}

	const auto groupName = dialog.groupName();
	sendBlockRequest( dialog.urls(), dialog.apps(), connectedComputers, &groupName );
	const auto groupId = dialog.groupId();
	for( const auto& computer : connectedComputers )
	{
		const auto uid = computer->computer().networkObjectUid();
		if( uid.isNull() == false )
		{
			settings.assignments.insert( uid.toString( QUuid::WithoutBraces ), groupId );
		}
	}
	userConfig.setGroupSettings( settings.toJson() );
	userConfig.flushStore();
}



bool AccessBlockFeaturePlugin::controlFeature( Feature::Uid featureUid, Operation operation,
											   const QVariantMap& arguments,
											   const ComputerControlInterfaceList& computerControlInterfaces )
{
	if( featureUid != m_accessBlockFeature.uid() )
	{
		return false;
	}

	if( operation == Operation::Start )
	{
		const auto urlsKey = argToString( Argument::BlockedUrls );
		const auto appsKey = argToString( Argument::BlockedApps );
		if( hasValidRuleList( arguments, urlsKey ) == false || hasValidRuleList( arguments, appsKey ) == false )
		{
			vWarning() << "AccessBlock: blockedUrls and blockedApps must be arrays of strings";
			return false;
		}
		QStringList defaultUrls;
		QStringList defaultApps;
		// Only the CLI has the same user profile as Master. Service-side callers supply rules explicitly.
		if( VeyonCore::component() == VeyonCore::Component::CLI &&
			( arguments.contains( urlsKey ) == false || arguments.contains( appsKey ) == false ) )
		{
			const auto profileName = QStringLiteral("VeyonMaster");
			Configuration::Object profile( Configuration::Store::Backend::JsonFile, Configuration::Store::Scope::User, profileName );
			profile.mergeUserTemplate( profileName );
			AccessBlockUserConfiguration userConfig( &profile );
			const AccessBlockGroupSettings settings( userConfig.groupSettings() );
			defaultUrls = settings.commonUrls( m_configuration.blockedUrls() );
			defaultApps = settings.commonApps( m_configuration.blockedApps() );
		}

		const auto urls = AccessBlockGroupSettings::uniqueRules( arguments.value( urlsKey, defaultUrls ).toStringList() );
		const auto apps = AccessBlockGroupSettings::uniqueRules( arguments.value( appsKey, defaultApps ).toStringList() );
		if( urls.isEmpty() && apps.isEmpty() )
		{
			vWarning() << "AccessBlock: start requires at least one URL or application rule";
			return false;
		}

		sendBlockRequest( urls, apps, computerControlInterfaces );
		return true;
	}

	if( operation == Operation::Stop )
	{
		sendBlockRequest( {}, {}, computerControlInterfaces );
		return true;
	}

	return false;
}



void AccessBlockFeaturePlugin::sendBlockRequest( const QStringList& urls, const QStringList& apps,
												const ComputerControlInterfaceList& computers, const QString* trackedGroup )
{
	FeatureMessage request{m_accessBlockFeature.uid(), FeatureMessage::Command::Default};
	request.addArgument( Argument::BlockedUrls, urls );
	request.addArgument( Argument::BlockedApps, apps );
	FeatureMessage requestWithResult( request );
	const auto requestId = QUuid::createUuid();
	requestWithResult.addArgument( Argument::RequestId, requestId );
	const bool clearing = urls.isEmpty() && apps.isEmpty();
	const auto query = AccessBlockProtocol::makeMessage( AccessBlockProtocol::Command::QueryCapabilities );
	AccessBlockProtocol::Envelope queryEnvelope;
	AccessBlockProtocol::decode( query, &queryEnvelope, nullptr );
	for( const auto& computer : computers )
	{
		if( trackedGroup || ( clearing && computer->accessBlockRequest().time.isValid() &&
							  computer->state() == ComputerControlInterface::State::Connected ) )
		{
			computer->sendAccessBlockRequest( requestWithResult, requestId, trackedGroup ? *trackedGroup : QString(), urls, apps );
		}
		else
		{
			computer->sendFeatureMessage( request );
		}
		computer.data()->QObject::setProperty( "accessBlockV2PendingCommandId", queryEnvelope.commandId );
		computer->sendFeatureMessage( query );
	}
}



bool AccessBlockFeaturePlugin::handleFeatureMessage( VeyonServerInterface& server,
													 const MessageContext& messageContext,
													 const FeatureMessage& message )
{
	if( message.featureUid() == m_accessBlockV2Feature.uid() )
	{
		AccessBlockProtocol::Envelope envelope;
		QString decodeError;
		if( AccessBlockProtocol::decode( message, &envelope, &decodeError ) == false )
		{
			QCborMap payload;
			payload.insert( QStringLiteral("state"), QStringLiteral("Rejected") );
			payload.insert( QStringLiteral("reason"), QStringLiteral("InvalidEnvelope") );
			return server.sendFeatureMessageReply(
					messageContext,
					AccessBlockProtocol::makeMessage( AccessBlockProtocol::Command::Rejected, payload ) );
		}

		switch( message.command<AccessBlockProtocol::Command>() )
		{
		case AccessBlockProtocol::Command::QueryCapabilities:
		{
			QCborMap payload;
			payload.insert( QStringLiteral("state"), QStringLiteral("LegacyCompatibility") );
			payload.insert( QStringLiteral("machineSingletonBroker"), false );
			payload.insert( QStringLiteral("policyMutationV2"), false );
			payload.insert( QStringLiteral("browserPolicyWrittenVerified"), false );
			#ifdef Q_OS_WIN
			payload.insert( QStringLiteral("resolvedDomainNetworkBestEffort"), true );
			payload.insert( QStringLiteral("processContainment"), QStringLiteral("SnapshotWeakLatency") );
			#else
			payload.insert( QStringLiteral("resolvedDomainNetworkBestEffort"), false );
			payload.insert( QStringLiteral("processContainment"), QStringLiteral("Unsupported") );
			#endif
			return server.sendFeatureMessageReply(
					messageContext,
					AccessBlockProtocol::makeMessage(
							AccessBlockProtocol::Command::CapabilitiesResult, payload, &envelope ) );
		}
		case AccessBlockProtocol::Command::QueryStatus:
		{
			QCborMap payload;
			payload.insert( QStringLiteral("state"), QStringLiteral("LegacyUnverified") );
			payload.insert( QStringLiteral("desiredRevision"), 0 );
			payload.insert( QStringLiteral("managedAppliedHash"), QByteArray{} );
			return server.sendFeatureMessageReply(
					messageContext,
					AccessBlockProtocol::makeMessage(
							AccessBlockProtocol::Command::StatusResult, payload, &envelope ) );
		}
		default:
		{
			QCborMap payload;
			payload.insert( QStringLiteral("state"), QStringLiteral("Rejected") );
			payload.insert( QStringLiteral("reason"), QStringLiteral("BrokerNotReady") );
			payload.insert( QStringLiteral("detail"),
							QStringLiteral("V2 mutation is disabled until singleton broker cutover") );
			return server.sendFeatureMessageReply(
					messageContext,
					AccessBlockProtocol::makeMessage(
							AccessBlockProtocol::Command::Rejected, payload, &envelope ) );
		}
		}
	}

	if( message.featureUid() != m_accessBlockFeature.uid() )
	{
		return false;
	}
	if( message.command<FeatureMessage::Command>() != FeatureMessage::Command::Default ||
		message.hasArgument( Argument::BlockedUrls ) == false ||
		message.hasArgument( Argument::BlockedApps ) == false ||
		message.argument( Argument::BlockedUrls ).userType() != QMetaType::QStringList ||
		message.argument( Argument::BlockedApps ).userType() != QMetaType::QStringList )
	{
		vWarning() << "AccessBlock: rejected malformed legacy message";
		return true;
	}

	const auto blockedUrls = message.argument( Argument::BlockedUrls ).toStringList();
	const auto blockedApps = message.argument( Argument::BlockedApps ).toStringList();
	const bool active = blockedUrls.isEmpty() == false || blockedApps.isEmpty() == false;
	const auto requestIdArgument = message.argument( Argument::RequestId );
	const auto requestId = requestIdArgument.userType() == QMetaType::QUuid ? requestIdArgument.toUuid() : QUuid();
	const auto replyWithResult = [this, &server, messageContext, requestId]( bool applied ) {
		if( requestId.isNull() == false && messageContext.connection() && messageContext.ioDevice() )
		{
			FeatureMessage reply{m_accessBlockFeature.uid(), LegacyCommand::Result};
			reply.addArgument( Argument::RequestId, requestId );
			reply.addArgument( Argument::Applied, applied );
			server.sendFeatureMessageReply( messageContext, reply );
		}
	};

	// default log level is Warning, so use vCritical() to make this visible
	vCritical() << "SERVER: AccessBlock" << ( active ? "active" : "inactive" )
				<< "URL rule count:" << blockedUrls.size()
				<< "application rule count:" << blockedApps.size();

	if( active )
	{
		const bool appsApplied = m_processBlocker.apply( blockedApps );
		m_urlBlocker.apply( blockedUrls, [replyWithResult, appsApplied]( bool urlsApplied ) {
			replyWithResult( appsApplied && urlsApplied );
		} );
	}
	else
	{
		m_processBlocker.clear();
		replyWithResult( m_urlBlocker.clear() );
	}

	return true;
}



bool AccessBlockFeaturePlugin::handleFeatureMessage(
		ComputerControlInterface::Pointer computerControlInterface,
		const FeatureMessage& message )
{
	if( computerControlInterface && message.featureUid() == m_accessBlockFeature.uid() &&
		message.command<LegacyCommand>() == LegacyCommand::Result )
	{
		const auto requestId = message.argument( Argument::RequestId );
		const auto applied = message.argument( Argument::Applied );
		if( requestId.userType() == QMetaType::QUuid && requestId.toUuid().isNull() == false &&
			applied.userType() == QMetaType::Bool )
		{
			computerControlInterface->updateAccessBlockResult( requestId.toUuid(), applied.toBool() );
		}
		return true;
	}
	if( message.featureUid() != m_accessBlockV2Feature.uid() || computerControlInterface.isNull() )
	{
		return false;
	}

	AccessBlockProtocol::Envelope envelope;
	QString decodeError;
	if( AccessBlockProtocol::decode( message, &envelope, &decodeError ) == false )
	{
		computerControlInterface.data()->QObject::setProperty( "accessBlockV2LastError", decodeError );
		return true;
	}
	const auto command = message.command<AccessBlockProtocol::Command>();
	if( command != AccessBlockProtocol::Command::Accepted &&
		command != AccessBlockProtocol::Command::ApplyResult &&
		command != AccessBlockProtocol::Command::StatusResult &&
		command != AccessBlockProtocol::Command::Rejected &&
		command != AccessBlockProtocol::Command::CapabilitiesResult )
	{
		computerControlInterface.data()->QObject::setProperty(
				"accessBlockV2LastError", QStringLiteral("unexpected request command from server") );
		return true;
	}
	const auto pendingCommandId = computerControlInterface->property(
			"accessBlockV2PendingCommandId" ).toUuid();
	if( pendingCommandId.isNull() || pendingCommandId != envelope.commandId )
	{
		computerControlInterface.data()->QObject::setProperty(
				"accessBlockV2LastError", QStringLiteral("uncorrelated or stale response") );
		return true;
	}

	computerControlInterface.data()->QObject::setProperty( "accessBlockV2LastCommand",
									 static_cast<int>( command ) );
	computerControlInterface.data()->QObject::setProperty( "accessBlockV2LastCommandId", envelope.commandId );
	computerControlInterface.data()->QObject::setProperty( "accessBlockV2LastPayload",
									 QVariant::fromValue( envelope.payload.toVariantMap() ) );
	computerControlInterface.data()->QObject::setProperty( "accessBlockV2LastError", QVariant{} );
	computerControlInterface.data()->QObject::setProperty( "accessBlockV2PendingCommandId", QVariant{} );
	return true;
}



bool AccessBlockFeaturePlugin::handleFeatureMessage( VeyonWorkerInterface& worker, const FeatureMessage& message )
{
	Q_UNUSED(worker)
	Q_UNUSED(message)

	return false;
}


bool AccessBlockFeaturePlugin::isFeatureActive( VeyonServerInterface&, Feature::Uid featureUid ) const
{
	return featureUid == m_accessBlockFeature.uid() && ( m_processBlocker.isActive() || m_urlBlocker.isActive() );
}



IMPLEMENT_CONFIG_PROXY(AccessBlockConfiguration)
IMPLEMENT_CONFIG_PROXY(AccessBlockUserConfiguration)
