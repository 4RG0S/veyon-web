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

#include <algorithm>

#include <QMessageBox>

#include "AccessBlockFeaturePlugin.h"
#include "AccessBlockApplyDialog.h"
#include "AccessBlockCatalog.h"
#include "AccessBlockGroupSettings.h"
#include "AccessBlockGroupsDialog.h"
#include "BuiltinFeatures.h"
#include "ComputerControlInterface.h"
#include "MonitoringMode.h"
#include "VeyonMasterInterface.h"
#include "VeyonServerInterface.h"


namespace
{
bool isValidRuleText( const QString& rule )
{
	return rule.trimmed().isEmpty() == false && rule.contains( QChar::Null ) == false;
}


bool hasValidRuleList( const QVariantMap& arguments, const QString& key )
{
	const auto it = arguments.constFind( key );
	if( it == arguments.constEnd() )
	{
		return true;
	}
	if( it->userType() == QMetaType::QStringList )
	{
		const auto rules = it->toStringList();
		return std::all_of( rules.cbegin(), rules.cend(), isValidRuleText );
	}
	if( it->userType() != QMetaType::QVariantList )
	{
		return false;
	}
	for( const auto& rule : it->toList() )
	{
		if( rule.userType() != QMetaType::QString || isValidRuleText( rule.toString() ) == false )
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
						  Feature::Flag::KeepActiveUntilExplicitStop | Feature::Flag::ReportControlFailure,
						  AccessBlockProtocol::legacyFeatureUid(),
						  Feature::Uid(),
						  tr( "Block access" ), {},
						  tr( "Choose a block group for the selected computers." ),
						  QStringLiteral(":/accessblock/access-block.png") ),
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
	auto displayedComputers = master.filteredComputerControlInterfaces();
	displayedComputers.removeAll( {} );
	auto preselectedComputers = master.selectedComputerControlInterfaces();
	preselectedComputers.removeAll( {} );
	for( const auto& computer : std::as_const( preselectedComputers ) )
	{
		if( displayedComputers.contains( computer ) == false )
		{
			displayedComputers.append( computer );
		}
	}
	if( displayedComputers.isEmpty() )
	{
		QMessageBox::information( master.mainWindow(), tr("Block access"),
								  tr("No computers are currently displayed. Select a location or computers on the left panel first.") );
		return;
	}

	AccessBlockUserConfiguration userConfig( master.userConfigurationObject() );
	AccessBlockGroupSettings settings( userConfig.groupSettings() );
	AccessBlockApplyDialog dialog( settings, settings.commonUrls( m_configuration.blockedUrls() ),
								   settings.commonApps( m_configuration.blockedApps() ),
								   displayedComputers, master.mainWindow(), preselectedComputers );
	const auto result = dialog.exec();
	if( result == QDialog::Rejected )
	{
		return;
	}

	const auto connectedComputers = dialog.targetComputers();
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

	const auto apps = dialog.apps();
	if( ProcessBlocker::areRulesValid( apps ) == false )
	{
		QMessageBox::warning( master.mainWindow(), tr("Block access"),
							  tr("The selected group contains an invalid or protected application rule.") );
		return;
	}
	const auto groupName = dialog.groupName();
	QString catalogError;
	const auto urls = dialog.urls( &catalogError );
	if( catalogError.isEmpty() )
	{
		catalogError = AccessBlockCatalog::limitError( urls, apps );
	}
	if( !catalogError.isEmpty() )
	{
		QMessageBox::warning( master.mainWindow(), tr("Block access"), catalogError );
		return;
	}
	if( !sendBlockRequest( urls, apps, connectedComputers, &groupName ) )
	{
		return;
	}
	const auto assignment = AccessBlockGroupSettings::assignmentValue( dialog.groupIds() );
	for( const auto& computer : connectedComputers )
	{
		const auto uid = computer->computer().networkObjectUid();
		if( uid.isNull() == false )
		{
			settings.assignments.insert( uid.toString( QUuid::WithoutBraces ), assignment );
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
			vWarning() << "AccessBlock: blockedUrls and blockedApps must be arrays of non-blank strings";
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
			if( !arguments.contains( urlsKey ) )
			{
				QString catalogError;
				defaultUrls = AccessBlockCatalog::instance().effectiveUrls(
						settings.commonUrls( m_configuration.blockedUrls() ), settings.commonServices(), &catalogError );
				if( !catalogError.isEmpty() )
				{
					vWarning() << "AccessBlock:" << catalogError;
					return false;
				}
			}
			defaultApps = settings.commonApps( m_configuration.blockedApps() );
		}

		const auto urls = AccessBlockGroupSettings::uniqueRules( arguments.value( urlsKey, defaultUrls ).toStringList() );
		const auto apps = AccessBlockGroupSettings::uniqueRules( arguments.value( appsKey, defaultApps ).toStringList(),
															   Qt::CaseInsensitive );
		if( urls.isEmpty() && apps.isEmpty() )
		{
			vWarning() << "AccessBlock: start requires at least one URL or application rule";
			return false;
		}

		if( ProcessBlocker::areRulesValid( apps ) == false )
		{
			vWarning() << "AccessBlock: invalid or protected application rule";
			return false;
		}
		return sendBlockRequest( urls, apps, computerControlInterfaces );
	}

	if( operation == Operation::Stop )
	{
		return sendBlockRequest( {}, {}, computerControlInterfaces );
	}

	return false;
}



bool AccessBlockFeaturePlugin::sendBlockRequest( const QStringList& urls, const QStringList& apps,
												const ComputerControlInterfaceList& computers, const QString* trackedGroup )
{
	const auto error = AccessBlockCatalog::limitError( urls, apps );
	if( !error.isEmpty() )
	{
		vWarning() << "AccessBlock:" << error;
		return false;
	}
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
	bool allQueued = true;
	for( const auto& computer : computers )
	{
		bool queued;
		if( trackedGroup || ( clearing && computer->accessBlockRequest().time.isValid() &&
							  computer->state() == ComputerControlInterface::State::Connected ) )
		{
			queued = computer->sendAccessBlockRequest( requestWithResult, requestId, trackedGroup ? *trackedGroup : QString(), urls, apps );
		}
		else
		{
			// Give untracked mutations a delivery ID too so the transport discards them on disconnect.
			queued = computer->sendFeatureMessage( request, requestId );
		}
		if( queued )
		{
			computer.data()->QObject::setProperty( "accessBlockV2PendingCommandId", queryEnvelope.commandId );
			computer->sendFeatureMessage( query );
		}
		allQueued &= queued;
	}
	return allQueued;
}



bool AccessBlockFeaturePlugin::handleFeatureMessage( VeyonServerInterface& server,
													 const MessageContext& messageContext,
													 const FeatureMessage& message )
{
	if( VeyonCore::builtinFeatures().monitoringMode().isPing( message ) )
	{
		// Idle clients also need updates when no framebuffer messages are sent.
		sendAsyncFeatureMessages( server, messageContext );
		return true;
	}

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
	if( message.command<FeatureMessage::Command>() != FeatureMessage::Command::Default )
	{
		return false;
	}

	const auto requestIdArgument = message.argument( Argument::RequestId );
	const auto requestId = requestIdArgument.userType() == QMetaType::QUuid ? requestIdArgument.toUuid() : QUuid();
	const auto replyWithResult = [this, &server, messageContext, requestId]( bool applied, const QUuid& revision = {} ) {
		if( requestId.isNull() == false && messageContext.connection() && messageContext.ioDevice() )
		{
			FeatureMessage reply{m_accessBlockFeature.uid(), LegacyCommand::Result};
			reply.addArgument( Argument::RequestId, requestId );
			reply.addArgument( Argument::Applied, applied );
			if( applied && revision == m_policyRevision )
			{
				reply.addArgument( Argument::PolicyRevision, revision );
				reply.addArgument( Argument::Active, isFeatureActive( server, m_accessBlockFeature.uid() ) );
				reply.addArgument( Argument::AppTerminationConfirmed, m_processBlocker.appTerminationConfirmed() );
				reply.addArgument( Argument::BrowserEnforcementUnconfirmed, m_urlBlocker.browserEnforcementUnconfirmed() );
			}
			server.sendFeatureMessageReply( messageContext, reply );
		}
	};
	if( message.hasArgument( Argument::BlockedUrls ) == false ||
		message.hasArgument( Argument::BlockedApps ) == false ||
		message.argument( Argument::BlockedUrls ).userType() != QMetaType::QStringList ||
		message.argument( Argument::BlockedApps ).userType() != QMetaType::QStringList )
	{
		vWarning() << "AccessBlock: rejected malformed legacy message";
		replyWithResult( false );
		return true;
	}

	const auto blockedUrls = message.argument( Argument::BlockedUrls ).toStringList();
	const auto blockedApps = message.argument( Argument::BlockedApps ).toStringList();
	const bool active = blockedUrls.isEmpty() == false || blockedApps.isEmpty() == false;
	if( ProcessBlocker::areRulesValid( blockedApps ) == false ||
		std::all_of( blockedUrls.cbegin(), blockedUrls.cend(), isValidRuleText ) == false )
	{
		vWarning() << "AccessBlock: rejected invalid legacy rules";
		replyWithResult( false );
		return true;
	}
	// default log level is Warning, so use vCritical() to make this visible
	vCritical() << "SERVER: AccessBlock" << ( active ? "active" : "inactive" )
				<< "URL rule count:" << blockedUrls.size()
				<< "application rule count:" << blockedApps.size();

	m_urlBlocker.apply( blockedUrls, [this, replyWithResult, blockedApps]( bool urlsApplied ) {
		// Install the validated app rules after the browser and WFP commit. Process termination cannot be rolled back.
		if( urlsApplied && m_processBlocker.apply( blockedApps ) )
		{
			m_policyRevision = QUuid::createUuid();
			replyWithResult( true, m_policyRevision );
		}
		else
		{
			replyWithResult( false );
		}
	} );

	return true;
}



bool AccessBlockFeaturePlugin::handleFeatureMessage(
		ComputerControlInterface::Pointer computerControlInterface,
		const FeatureMessage& message )
{
	if( computerControlInterface && message.featureUid() == m_accessBlockFeature.uid() )
	{
		const auto revisionArgument = message.argument( Argument::PolicyRevision );
		const auto activeArgument = message.argument( Argument::Active );
		const auto terminationArgument = message.argument( Argument::AppTerminationConfirmed );
		const auto browserArgument = message.argument( Argument::BrowserEnforcementUnconfirmed );
		const auto revision = revisionArgument.userType() == QMetaType::QUuid && activeArgument.userType() == QMetaType::Bool
				? revisionArgument.toUuid() : QUuid();
		const ComputerControlInterface::AccessBlockStatus status{
			revision, activeArgument.toBool(),
			terminationArgument.userType() == QMetaType::Bool ? std::optional{terminationArgument.toBool()} : std::nullopt,
			browserArgument.userType() == QMetaType::Bool ? std::optional{browserArgument.toBool()} : std::nullopt
		};
		if( message.command<LegacyCommand>() == LegacyCommand::Status )
		{
			computerControlInterface->setAccessBlockStatus( status );
			return true;
		}
		if( message.command<LegacyCommand>() == LegacyCommand::Result )
		{
			const auto requestId = message.argument( Argument::RequestId );
			const auto applied = message.argument( Argument::Applied );
			if( requestId.userType() == QMetaType::QUuid && requestId.toUuid().isNull() == false &&
				applied.userType() == QMetaType::Bool )
			{
				computerControlInterface->updateAccessBlockResult( requestId.toUuid(), applied.toBool(), status );
			}
			return true;
		}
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



void AccessBlockFeaturePlugin::sendAsyncFeatureMessages( VeyonServerInterface& server, const MessageContext& messageContext )
{
	auto* socket = messageContext.ioDevice();
	if( socket == nullptr )
	{
		return;
	}
	const auto active = isFeatureActive( server, m_accessBlockFeature.uid() );
	const auto appTerminationConfirmed = m_processBlocker.appTerminationConfirmed();
	const auto browserEnforcementUnconfirmed = m_urlBlocker.browserEnforcementUnconfirmed();
	if( socket->property( "accessBlockReportedRevision" ).toUuid() == m_policyRevision &&
		socket->property( "accessBlockReportedActive" ).toBool() == active &&
		socket->property( "accessBlockReportedAppTerminationConfirmed" ).toBool() == appTerminationConfirmed &&
		socket->property( "accessBlockReportedBrowserEnforcementUnconfirmed" ).toBool() == browserEnforcementUnconfirmed )
	{
		return;
	}
	if( server.sendFeatureMessageReply( messageContext, FeatureMessage{m_accessBlockFeature.uid(), LegacyCommand::Status}
			.addArgument( Argument::PolicyRevision, m_policyRevision ).addArgument( Argument::Active, active )
			.addArgument( Argument::AppTerminationConfirmed, appTerminationConfirmed )
			.addArgument( Argument::BrowserEnforcementUnconfirmed, browserEnforcementUnconfirmed ) ) )
	{
		socket->setProperty( "accessBlockReportedRevision", m_policyRevision );
		socket->setProperty( "accessBlockReportedActive", active );
		socket->setProperty( "accessBlockReportedAppTerminationConfirmed", appTerminationConfirmed );
		socket->setProperty( "accessBlockReportedBrowserEnforcementUnconfirmed", browserEnforcementUnconfirmed );
	}
}



IMPLEMENT_CONFIG_PROXY(AccessBlockConfiguration)
IMPLEMENT_CONFIG_PROXY(AccessBlockUserConfiguration)
