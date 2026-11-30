/*
 * ProcessBlocker.h - blocks execution of programs on the local (slave) machine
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

#include <QObject>
#include <QStringList>
#include <QTimer>

// Legacy containment backend. It intentionally remains a snapshot reconciler:
// the v2 capability layer must not advertise it as execution prevention.
class ProcessBlocker : public QObject
{
	Q_OBJECT
public:
	explicit ProcessBlocker( QObject* parent = nullptr );
	static bool areRulesValid( const QStringList& apps );

	// Start blocking the given programs, replacing any previously blocked set.
	// An empty list is equivalent to clear().
	// The result reports whether the rules were installed. Active processes are reconciled by polling.
	bool apply( const QStringList& apps );

	// Stop all process blocking started by this class.
	void clear();
	bool isActive() const;
	bool appTerminationConfirmed() const { return m_appTerminationConfirmed; }

private:
	bool pollProcesses();

	QStringList m_blockedApps;
	bool m_appTerminationConfirmed{true};
	QTimer m_pollTimer{this};

};
