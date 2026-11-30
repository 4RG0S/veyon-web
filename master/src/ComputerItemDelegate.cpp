/*
 * ComputerItemDelegate.cpp - implementation of ComputerItemDelegate

 * Copyright (c) 2025-2026 Tobias Junghans <tobydox@veyon.io>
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

#include <QPainter>

#include "ComputerControlListModel.h"
#include "ComputerItemDelegate.h"
#include "FeatureManager.h"


ComputerItemDelegate::ComputerItemDelegate(QObject* parent) :
	QStyledItemDelegate(parent)
{
	initFeaturePixmaps();
}



void ComputerItemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
	auto thumbnail = option;
	thumbnail.rect.adjust( 0, 0, 0, -( option.fontMetrics.height() + BadgeVerticalPadding ) );
	QStyledItemDelegate::paint(painter, thumbnail, index);

	if (index.isValid() && index.model())
	{
		const auto computer = index.data( ComputerControlListModel::ControlInterfaceRole ).value<ComputerControlInterface::Pointer>();
		drawFeatureIcons( painter, option.rect.topLeft(), computer );
		const auto badge = index.data( ComputerControlListModel::AccessBlockRequestRole ).toString();
		if( computer && badge.isEmpty() == false )
		{
			drawAccessBlockBadge( painter, option, badge, *computer );
		}
	}
}



void ComputerItemDelegate::drawAccessBlockBadge( QPainter* painter, const QStyleOptionViewItem& option,
												const QString& text, const ComputerControlInterface& controlInterface ) const
{
	const auto& request = controlInterface.accessBlockRequest();
	using Delivery = ComputerControlInterface::AccessBlockRequest::Delivery;
	const bool connected = controlInterface.state() == ComputerControlInterface::State::Connected;
	const bool showingStatus = controlInterface.showAccessBlockStatus();
	const auto& status = controlInterface.accessBlockStatus();
	const bool blocked = showingStatus ? ( status.active && status.appTerminationConfirmed == true ) :
			( request.delivery == Delivery::Confirmed && request.group.isEmpty() == false && request.apps.isEmpty() );
	const bool dark = option.palette.color( QPalette::Base ).lightness() < 128;
	QColor ink = dark ? QColor( "#e1e4e9" ) : QColor( "#414950" );
	QColor fill = dark ? QColor( "#35393e" ) : QColor( "#e9edf0" );
	if( connected && showingStatus == false && ( request.delivery == Delivery::Failed || request.delivery == Delivery::Rejected ) )
	{
		ink = dark ? QColor( "#ffc7ce" ) : QColor( "#941c2b" );
		fill = dark ? QColor( "#571e27" ) : QColor( "#fce7ea" );
	}
	else if( connected && blocked )
	{
		ink = dark ? QColor( "#d4e7ff" ) : QColor( "#164981" );
		fill = dark ? QColor( "#233e60" ) : QColor( "#e3efff" );
	}

	constexpr int textPadding = 7;
	const auto availableWidth = option.rect.width() - 2 * textPadding - 4;
	if( availableWidth <= 0 )
	{
		return;
	}
	const auto label = option.fontMetrics.elidedText( text, Qt::ElideMiddle, availableWidth );
	const auto width = option.fontMetrics.horizontalAdvance( label ) + 2 * textPadding;
	const auto height = option.fontMetrics.height() + 3;
	const QRect rect( option.rect.x() + ( option.rect.width() - width ) / 2,
					  option.rect.bottom() - height - 2, width, height );

	painter->save();
	painter->setFont( option.font );
	painter->setRenderHint( QPainter::Antialiasing );
	painter->setPen( Qt::NoPen );
	painter->setBrush( fill );
	painter->drawRoundedRect( rect, 5, 5 );
	painter->setPen( ink );
	painter->drawText( rect, Qt::AlignCenter, label );
	painter->restore();
}



QSize ComputerItemDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
	QStyleOptionViewItem opt = option;
	const auto style = QApplication::style();

	if (index.model())
	{
		QSize maxSize;
		for (int i = 0; i < index.model()->rowCount(); ++i)
		{
			initStyleOption(&opt, index.model()->index(i, 0));
			const auto rowSize = style->sizeFromContents(QStyle::CT_ItemViewItem, &opt, QSize(), nullptr);
			maxSize = maxSize.expandedTo(rowSize);
		}
		maxSize.rheight() += option.fontMetrics.height() + BadgeVerticalPadding;
		return maxSize;
	}

	initStyleOption(&opt, index);
	auto size = style->sizeFromContents(QStyle::CT_ItemViewItem, &opt, QSize(), nullptr);
	size.rheight() += option.fontMetrics.height() + BadgeVerticalPadding;
	return size;
}



void ComputerItemDelegate::initFeaturePixmaps()
{
	for (const auto& feature : VeyonCore::featureManager().features() )
	{
		if (feature.testFlag(Feature::Flag::Master) && !feature.iconUrl().isEmpty())
		{
			m_featurePixmaps[feature.uid()] = QIcon(feature.iconUrl()).pixmap(QSize(OverlayIconSize, OverlayIconSize));
		}
	}
}



void ComputerItemDelegate::drawFeatureIcons(QPainter* painter, const QPoint& pos, ComputerControlInterface::Pointer controlInterface) const
{
	if (painter &&
		controlInterface &&
		controlInterface->state() == ComputerControlInterface::State::Connected)
	{
		auto count = 0;
		for (const auto& feature : controlInterface->activeFeatures())
		{
			if (m_featurePixmaps.contains(feature))
			{
				count++;
			}
		}

		if (count == 0)
		{
			return;
		}

		int x = pos.x() + OverlayIconsPadding;
		const int y = pos.y() + OverlayIconsPadding;

		painter->setRenderHint(QPainter::Antialiasing);
		painter->setBrush(QColor(255, 255, 255, 192));
		painter->setPen(QColor(25, 140, 179));
		painter->drawRoundedRect(QRect(x, y, count * (OverlayIconSize + OverlayIconSpacing), OverlayIconSize),
								 OverlayIconsRadius, OverlayIconsRadius);

		for (const auto& feature : controlInterface->activeFeatures())
		{
			const auto it = m_featurePixmaps.find(feature);
			if (it != m_featurePixmaps.constEnd())
			{
				painter->drawPixmap(QPoint(x, y), *it);
				x += OverlayIconSize + OverlayIconSpacing;
			}
		}
	}
}
