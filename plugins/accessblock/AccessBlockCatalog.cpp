// SPDX-License-Identifier: GPL-2.0-or-later
#include "AccessBlockCatalog.h"
#include "AccessBlockGroupSettings.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

const AccessBlockCatalog& AccessBlockCatalog::instance()
{
	static const AccessBlockCatalog catalog;
	return catalog;
}


AccessBlockCatalog::AccessBlockCatalog()
{
	QFile file( QStringLiteral(":/accessblock/catalog.json") );
	const auto document = file.open( QIODevice::ReadOnly ) ? QJsonDocument::fromJson( file.readAll() ) : QJsonDocument{};
	const auto root = document.object();
	const auto services = root.value( QStringLiteral("services") ).toArray();
	m_error = QCoreApplication::translate( "AccessBlockCatalog", "The bundled service catalog is missing or invalid." );
	if( root.value( QStringLiteral("schema") ).toInt() != 1 || services.isEmpty() )
	{
		return;
	}
	static const QRegularExpression hostname{QStringLiteral(
		R"(^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?(?:\.[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?)+$)")};
	QSet<QString> ids;
	for( const auto& value : services )
	{
		const auto service = value.toObject();
		const auto id = service.value( QStringLiteral("id") ).toString();
		const auto domains = service.value( QStringLiteral("domains") ).toArray();
		if( id.isEmpty() || ids.contains( id ) || domains.isEmpty() ||
			service.value( QStringLiteral("name") ).toString().isEmpty() )
		{
			return;
		}
		ids.insert( id );
		for( const auto& domain : domains )
		{
			const auto rule = domain.toObject();
			const auto host = rule.value( QStringLiteral("host") ).toString();
			if( host.size() > 253 || !hostname.match( host ).hasMatch() ||
				!rule.value( QStringLiteral("exact") ).isBool() )
			{
				return;
			}
		}
	}
	QHash<QString, QStringList> retired;
	if( root.contains( QStringLiteral("retired") ) )
	{
		const auto retiredValue = root.value( QStringLiteral("retired") );
		if( !retiredValue.isObject() )
		{
			return;
		}
		const auto retiredObject = retiredValue.toObject();
		for( auto it = retiredObject.constBegin(); it != retiredObject.constEnd(); ++it )
		{
			if( it.key().isEmpty() || ids.contains( it.key() ) || !it.value().isArray() )
			{
				return;
			}
			QStringList replacements;
			for( const auto& entry : it.value().toArray() )
			{
				const auto target = entry.toString();
				if( !entry.isString() || !ids.contains( target ) )
				{
					return;
				}
				replacements.append( target );
			}
			retired.insert( it.key(), AccessBlockGroupSettings::uniqueRules( replacements ) );
		}
	}
	m_services = services;
	m_retired = retired;
	m_revision = root.value( QStringLiteral("sources") ).toObject()
			.value( QStringLiteral("dlc") ).toObject().value( QStringLiteral("commit") ).toString();
	m_error.clear();
}


QStringList AccessBlockCatalog::resolveServiceIds( const QStringList& serviceIds ) const
{
	QStringList resolved;
	for( const auto& id : serviceIds )
	{
		const auto retiredIt = m_retired.constFind( id );
		if( retiredIt != m_retired.constEnd() )
		{
			resolved.append( retiredIt.value() );
		}
		else
		{
			resolved.append( id );
		}
	}
	return AccessBlockGroupSettings::uniqueRules( resolved );
}


QStringList AccessBlockCatalog::urls( const QStringList& serviceIds, QString* error ) const
{
	QString localError;
	if( error == nullptr )
	{
		error = &localError;
	}
	error->clear();
	if( serviceIds.isEmpty() )
	{
		return {};
	}
	if( !m_error.isEmpty() )
	{
		*error = m_error;
		return {};
	}
	const auto resolvedIds = resolveServiceIds( serviceIds );
	QSet<QString> suffixes;
	QSet<QString> exactHosts;
	for( const auto& id : resolvedIds )
	{
		bool found = false;
		for( const auto& value : m_services )
		{
			const auto service = value.toObject();
			if( service.value( QStringLiteral("id") ).toString() != id )
			{
				continue;
			}
			found = true;
			for( const auto& domain : service.value( QStringLiteral("domains") ).toArray() )
			{
				const auto rule = domain.toObject();
				auto& destination = rule.value( QStringLiteral("exact") ).toBool() ? exactHosts : suffixes;
				destination.insert( rule.value( QStringLiteral("host") ).toString() );
			}
			break;
		}
		if( !found )
		{
			*error = QCoreApplication::translate( "AccessBlockCatalog", "Unknown service in the saved block group: %1" ).arg( id );
			return {};
		}
	}
	const auto coveredByParent = [&suffixes]( const QString& host ) {
		for( auto dot = host.indexOf( QLatin1Char('.') ); dot >= 0; dot = host.indexOf( QLatin1Char('.'), dot + 1 ) )
		{
			if( suffixes.contains( host.mid( dot + 1 ) ) )
			{
				return true;
			}
		}
		return false;
	};
	QStringList result;
	const auto append = [&result]( const QString& host ) {
		// Schemes route these rules to Chrome/Edge in existing slaves, bypassing DNS-to-IP expansion.
		result.append( QStringLiteral("http://") + host );
		result.append( QStringLiteral("https://") + host );
	};
	for( const auto& host : suffixes )
	{
		if( !coveredByParent( host ) )
		{
			append( host );
		}
	}
	for( const auto& host : exactHosts )
	{
		if( !suffixes.contains( host ) && !coveredByParent( host ) )
		{
			append( QLatin1Char('.') + host );
		}
	}
	result.sort();
	return result;
}


QStringList AccessBlockCatalog::effectiveUrls( const QStringList& manualUrls, const QStringList& serviceIds, QString* error ) const
{
	QString localError;
	if( error == nullptr )
	{
		error = &localError;
	}
	const auto generated = urls( serviceIds, error );
	if( !error->isEmpty() )
	{
		return {};
	}
	return AccessBlockGroupSettings::uniqueRules( manualUrls + generated );
}


QString AccessBlockCatalog::limitError( const QStringList& urls, const QStringList& apps )
{
	if( urls.size() > MaximumUrls )
	{
		return QCoreApplication::translate( "AccessBlockCatalog", "This selection produces %1 URL rules (maximum %2). Select fewer services or remove manual rules." )
				.arg( urls.size() ).arg( MaximumUrls );
	}
	if( apps.size() > MaximumApps )
	{
		return QCoreApplication::translate( "AccessBlockCatalog", "This selection produces %1 application rules (maximum %2)." ).arg( apps.size() ).arg( MaximumApps );
	}
	return {};
}
