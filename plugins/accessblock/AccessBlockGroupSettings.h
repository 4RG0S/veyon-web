#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

struct AccessBlockGroupSettings
{
	explicit AccessBlockGroupSettings( const QJsonObject& settings ) :
		groups( settings.value( QStringLiteral("groups") ).toObject() ),
		assignments( settings.value( QStringLiteral("assignments") ).toObject() )
	{
	}

	QJsonObject toJson() const
	{
		return { { QStringLiteral("groups"), groups }, { QStringLiteral("assignments"), assignments } };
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

	static QStringList uniqueRules( const QStringList& rules )
	{
		QStringList unique;
		for( const auto& entry : rules )
		{
			const auto rule = entry.trimmed();
			if( rule.isEmpty() == false && unique.contains( rule, Qt::CaseInsensitive ) == false )
			{
				unique.append( rule );
			}
		}
		return unique;
	}

	QJsonObject groups;
	QJsonObject assignments;
};
