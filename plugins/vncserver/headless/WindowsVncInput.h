/*
 * WindowsVncInput.h - desktop input for the Windows headless VNC server
 *
 * Copyright (c) 2026 CHECK NODE contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <windows.h>

#include <QHash>
#include <QSize>

class WindowsVncInput
{
public:
	using SubmitInput = decltype( &SendInput );

	explicit WindowsVncInput( SubmitInput submitInput = SendInput );
	void keyEvent( const void* client, bool down, quint32 keySym );
	void pointerEvent( const void* client, int buttons, int x, int y, QSize screenSize );
	void releaseKeys( const void* client );
	void releaseClient( const void* client );

private:
	struct Key
	{
		WORD virtualKey{};
		DWORD flags{};
		quint32 character{};
	};

	Key translateKey( quint32 keySym ) const;
	bool sendKey( const Key& key, bool down );
	void releaseOwnerIfIdle();

	const SubmitInput m_submitInput;
	const void* m_owner{};
	QHash<quint32, Key> m_pressedKeys;
	int m_buttons{};
};
