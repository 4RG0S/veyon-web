// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QJsonArray>
#include <QStringList>

class AccessBlockCatalog
{
public:
	static const AccessBlockCatalog& instance();

	const QJsonArray& services() const { return m_services; }
	QString revision() const { return m_revision; }
	QString error() const { return m_error; }
	QStringList resolveServiceIds( const QStringList& serviceIds ) const;
	QStringList urls( const QStringList& serviceIds, QString* error ) const;
	QStringList effectiveUrls( const QStringList& manualUrls, const QStringList& serviceIds, QString* error ) const;

	// Conservative total URL budget. The server also accounts for foreign browser policy entries.
	static constexpr int MaximumUrls = 1000;
	// VariantStream::MaxContainerSize is 1024 for the legacy QStringList transport.
	static constexpr int MaximumApps = 1024;
	static QString limitError( const QStringList& urls, const QStringList& apps );

private:
	AccessBlockCatalog();
	QJsonArray m_services;
	QHash<QString, QStringList> m_retired;
	QString m_revision;
	QString m_error;
};
