/*
 * ScreenCapture.cpp - GDI-based desktop screen capture (Windows)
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

#include <windows.h>

#include "ScreenCapture.h"


ScreenCapture::~ScreenCapture()
{
	releaseResources();

	if( m_screenDc )
	{
		ReleaseDC( nullptr, static_cast<HDC>( m_screenDc ) );
		m_screenDc = nullptr;
	}
}



QSize ScreenCapture::screenSize() const
{
	return QSize( GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ) );
}



bool ScreenCapture::ensureResources( int width, int height )
{
	if( m_memDc != nullptr && m_bitmap != nullptr && m_width == width && m_height == height )
	{
		return true;
	}

	releaseResources();

	if( m_screenDc )
	{
		ReleaseDC( nullptr, static_cast<HDC>( m_screenDc ) );
	}
	m_screenDc = GetDC( nullptr );
	if( m_screenDc == nullptr )
	{
		return false;
	}

	auto screenDc = static_cast<HDC>( m_screenDc );
	m_memDc = CreateCompatibleDC( screenDc );
	m_bitmap = CreateCompatibleBitmap( screenDc, width, height );
	if( m_memDc == nullptr || m_bitmap == nullptr )
	{
		releaseResources();
		return false;
	}

	m_width = width;
	m_height = height;
	return true;
}



void ScreenCapture::releaseResources()
{
	if( m_memDc )
	{
		DeleteDC( static_cast<HDC>( m_memDc ) );
		m_memDc = nullptr;
	}
	if( m_bitmap )
	{
		DeleteObject( static_cast<HBITMAP>( m_bitmap ) );
		m_bitmap = nullptr;
	}
	m_width = 0;
	m_height = 0;
}



bool ScreenCapture::grab( unsigned char* dst, int width, int height )
{
	if( dst == nullptr || width <= 0 || height <= 0 )
	{
		return false;
	}

	if( ensureResources( width, height ) == false )
	{
		return false;
	}

	auto screenDc = static_cast<HDC>( m_screenDc );
	auto memDc = static_cast<HDC>( m_memDc );
	auto bitmap = static_cast<HBITMAP>( m_bitmap );
	const auto previousBitmap = SelectObject( memDc, bitmap );
	if( previousBitmap == nullptr )
	{
		return false;
	}

	const auto copied = BitBlt( memDc, 0, 0, width, height, screenDc, 0, 0, SRCCOPY );
	// GetDIBits requires the capture bitmap to be deselected.
	if( SelectObject( memDc, previousBitmap ) == nullptr )
	{
		releaseResources();
		return false;
	}
	if( copied == FALSE )
	{
		releaseResources();
		return false;
	}

	// extract as a top-down 32-bit BGRX image straight into the framebuffer
	BITMAPINFO bmi;
	ZeroMemory( &bmi, sizeof( bmi ) );
	bmi.bmiHeader.biSize = sizeof( BITMAPINFOHEADER );
	bmi.bmiHeader.biWidth = width;
	bmi.bmiHeader.biHeight = -height; // negative = top-down
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	if( GetDIBits( memDc, bitmap, 0, static_cast<UINT>( height ), dst, &bmi, DIB_RGB_COLORS ) != height )
	{
		releaseResources();
		return false;
	}
	return true;
}
