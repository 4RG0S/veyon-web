/*
 * AccessBlockConfiguration.h - configuration values for AccessBlock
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

#pragma once

#include <QJsonObject>

#include "VeyonConfiguration.h"
#include "Configuration/Proxy.h"

// Legacy defaults for profiles without common rules.
#define FOREACH_ACCESS_BLOCK_CONFIG_PROPERTY(OP) \
	OP( AccessBlockConfiguration, m_configuration, QStringList, blockedUrls, setBlockedUrls, "BlockedUrls", "AccessBlock", QStringList(), Configuration::Property::Flag::Standard )	\
	OP( AccessBlockConfiguration, m_configuration, QStringList, blockedApps, setBlockedApps, "BlockedApps", "AccessBlock", QStringList(), Configuration::Property::Flag::Standard )	\

DECLARE_CONFIG_PROXY(AccessBlockConfiguration, FOREACH_ACCESS_BLOCK_CONFIG_PROPERTY)

#define FOREACH_ACCESS_BLOCK_USER_CONFIG_PROPERTY(OP) \
	OP( AccessBlockUserConfiguration, m_configuration, QJsonObject, groupSettings, setGroupSettings, "GroupSettings", "AccessBlock", QJsonObject(), Configuration::Property::Flag::Standard )

DECLARE_CONFIG_PROXY(AccessBlockUserConfiguration, FOREACH_ACCESS_BLOCK_USER_CONFIG_PROPERTY)
