/*
 * UrlBlocker.h - blocks access to URLs on the local (slave) machine
 *
 * Copyright (c) 2026 CHECK NODE contributors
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

#pragma once

#include <functional>

#include <QElapsedTimer>
#include <QHostAddress>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVector>

// OWNER: P1 (web/URL blocking).
// Exact domains are blocked for all applications through Windows Filtering
// Platform. URL patterns containing a scheme or path use browser policy.
class UrlBlocker : public QObject
{
public:
	using Completion = std::function<void(bool)>;
	explicit UrlBlocker( QObject* parent = nullptr );
	~UrlBlocker() override;

	// Apply URL blocking for the given list, replacing any previously applied
	// set. An empty list is equivalent to clear().
	void apply( const QStringList& urls, Completion completion = {} );

	// Remove all URL blocking applied by this class.
	bool clear();
	bool isActive() const;

private:
	void applyNetworkFilters( Completion completion = {} );
	void completeNetworkRequest( bool success );
	void cancelNetworkResolution();
	void finishNetworkResolution( quint64 generation );
	bool replaceNetworkFilters( const QVector<QPair<QString, QHostAddress>>& resolvedAddresses );
	bool clearNetworkFilters();
	void closeNetworkEngine();
	bool applyBrowserPolicies( const QStringList& urls );
	bool clearBrowserPolicies();

	QStringList m_blockedDomains;
	QStringList m_blockedBrowserUrls;
	QVector<quint64> m_filterIds;
	QTimer m_refreshTimer;
	QTimer m_resolutionTimer;
	QVector<int> m_lookupIds;
	QSet<QString> m_pendingDomains;
	QVector<QPair<QString, QHostAddress>> m_resolvedAddresses;
	quint64 m_resolutionGeneration{};
	bool m_resolutionFailed{};
	Completion m_networkCompletion;
	void* m_filterEngine{};
	mutable QElapsedTimer m_browserStatusAge;
	mutable bool m_browserPoliciesActive{};

};
