#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

struct AccessBlockGroupSettings
{
	explicit AccessBlockGroupSettings( const QJsonObject& settings ) :
		groups( settings.value( QStringLiteral("groups") ).toObject() ),
		assignments( settings.value( QStringLiteral("assignments") ).toObject() ),
		m_common( settings.value( QStringLiteral("common") ).toObject() )
	{
	}

	QJsonObject toJson() const
	{
		return { { QStringLiteral("groups"), groups }, { QStringLiteral("assignments"), assignments },
				 { QStringLiteral("common"), m_common } };
	}

	QStringList commonUrls( const QStringList& legacyUrls ) const
	{
		const auto value = m_common.value( QStringLiteral("urls") );
		return value.isArray() ? rules( value ) : legacyUrls;
	}

	QStringList commonApps( const QStringList& legacyApps ) const
	{
		const auto value = m_common.value( QStringLiteral("apps") );
		return value.isArray() ? rules( value ) : legacyApps;
	}

	void setCommonRules( const QStringList& urls, const QStringList& apps )
	{
		m_common.insert( QStringLiteral("urls"), QJsonArray::fromStringList( urls ) );
		m_common.insert( QStringLiteral("apps"), QJsonArray::fromStringList( apps ) );
	}

	QStringList commonServices() const
	{
		return rules( m_common.value( QStringLiteral("services") ) );
	}

	void setCommonServices( const QStringList& services )
	{
		m_common.insert( QStringLiteral("services"), QJsonArray::fromStringList( services ) );
	}

	QStringList selectedServices( const QString& groupId ) const
	{
		return groupId.isEmpty() ? commonServices() : selectedServices( QStringList{groupId} );
	}

	QStringList selectedServices( const QStringList& groupIds ) const
	{
		auto services = commonServices();
		for( const auto& groupId : groupIds )
		{
			services.append( rules( groups.value( groupId ).toObject().value( QStringLiteral("services") ) ) );
		}
		return uniqueRules( services );
	}

	static bool hasAssignment( const QJsonValue& value )
	{
		return value.isString() || value.isArray();
	}

	static QStringList assignedGroupIds( const QJsonValue& value )
	{
		QStringList ids;
		if( value.isString() )
		{
			const auto single = value.toString().trimmed();
			if( single.isEmpty() == false )
			{
				ids.append( single );
			}
		}
		else if( value.isArray() )
		{
			ids = uniqueRules( rules( value ) );
		}
		ids.sort();
		return ids;
	}

	static QJsonValue assignmentValue( const QStringList& groupIds )
	{
		const auto unique = uniqueRules( groupIds );
		if( unique.isEmpty() )
		{
			return QStringLiteral("");
		}
		if( unique.size() == 1 )
		{
			return unique.first();
		}
		return QJsonArray::fromStringList( unique );
	}

	static QStringList rules( const QJsonValue& value )
	{
		QStringList rules;
		for( const auto& entry : value.toArray() )
		{
			const auto rule = entry.toString();
			if( rule.isEmpty() == false )
			{
				rules.append( rule );
			}
		}
		return rules;
	}

	static QStringList uniqueRules( const QStringList& rules, Qt::CaseSensitivity sensitivity = Qt::CaseSensitive )
	{
		QStringList unique;
		for( const auto& entry : rules )
		{
			const auto rule = entry.trimmed();
			if( rule.isEmpty() == false && unique.contains( rule, sensitivity ) == false )
			{
				unique.append( rule );
			}
		}
		return unique;
	}

	QJsonObject groups;
	QJsonObject assignments;

private:
	QJsonObject m_common;
};
