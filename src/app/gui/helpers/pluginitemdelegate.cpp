/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/helpers/pluginitemdelegate.h"
#include <QAbstractScrollArea>
#include <QApplication>
#include <QPainter>
#include <QStyle>
#include <QTextLayout>
#include <algorithm>
#include <cmath>

// Above and below a row's text and icon, so that rows can be told apart
static const int VERTICAL_MARGIN = 4;

static const QStyle *styleOf(const QStyleOptionViewItem &option)
{
	return option.widget ? option.widget->style() : QApplication::style();
}

// Where the text goes in an item, beside its box and icon
static QRect textRectOf(const QStyleOptionViewItem &option)
{
	// As Qt does, leaves a little room at each side
	const int margin = styleOf(option)->pixelMetric(QStyle::PM_FocusFrameHMargin, &option, option.widget) + 1;
	return styleOf(option)->subElementRect(QStyle::SE_ItemViewItemText, &option, option.widget).adjusted(margin, 0, -margin, 0);
}

// Lays an item's text out in lines of at most the width, with its bold part,
// and its red one if showRed is set. Returns the height.
static int layOut(QTextLayout &layout, const QModelIndex &index, int width, Qt::LayoutDirection direction, bool showRed)
{
	QTextOption textOption;
	textOption.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
	textOption.setTextDirection(direction);
	layout.setTextOption(textOption);

	QTextLayout::FormatRange bold;
	bold.start = 0;
	bold.length = index.data(PluginItemDelegate::BoldLengthRole).toInt();
	bold.format.setFontWeight(QFont::Bold);
	QVector<QTextLayout::FormatRange> formats = {bold};
	if (showRed) {
		QTextLayout::FormatRange red;
		red.start = index.data(PluginItemDelegate::RedStartRole).toInt();
		red.length = index.data(PluginItemDelegate::RedLengthRole).toInt();
		red.format.setForeground(Qt::red);
		formats << red;
	}
	layout.setFormats(formats);

	qreal height = 0;
	layout.beginLayout();
	for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
		line.setLineWidth(std::max(width, 1));
		line.setPosition(QPointF(0, height));
		height += line.height();
	}
	layout.endLayout();
	return (int)std::ceil(height);
}

void PluginItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	QStyleOptionViewItem item = option;
	initStyleOption(&item, index);
	item.showDecorationSelected = true;  // So that the text gets all the room there is
	const QRect textRect = textRectOf(item);

	// The style draws everything but the text
	QTextLayout layout(item.text, item.font);
	item.text.clear();
	styleOf(item)->drawControl(QStyle::CE_ItemViewItem, &item, painter, item.widget);

	const QPalette::ColorGroup group = !(item.state & QStyle::State_Enabled) ? QPalette::Disabled
		: item.state & QStyle::State_Active ? QPalette::Normal : QPalette::Inactive;
	// Windows' own style marks selected items in a light colour, and keeps the text's
	const bool highlighted = (item.state & QStyle::State_Selected) && !styleOf(item)->inherits("QWindowsVistaStyle");
	// Red is hard to read on a dark highlight
	const int height = layOut(layout, index, textRect.width(), item.direction, !highlighted);

	painter->save();
	painter->setClipRect(textRect, Qt::IntersectClip);
	painter->setPen(item.palette.color(group, highlighted ? QPalette::HighlightedText : QPalette::Text));
	layout.draw(painter, QPointF(textRect.left(), textRect.top() + std::max(0, (textRect.height() - height) / 2)));
	painter->restore();
}

QSize PluginItemDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	QStyleOptionViewItem item = option;
	initStyleOption(&item, index);
	item.showDecorationSelected = true;

	// The list is as wide as it is, and the text is wrapped to fit
	const QAbstractScrollArea *area = qobject_cast<const QAbstractScrollArea*>(item.widget);
	item.rect = QRect(0, 0, area ? area->viewport()->width() : option.rect.width(), item.decorationSize.height());
	const QRect textRect = textRectOf(item);

	QTextLayout layout(item.text, item.font);
	const int height = layOut(layout, index, textRect.width(), item.direction, false);
	return QSize(item.decorationSize.width(), std::max(height, item.decorationSize.height()) + 2 * VERTICAL_MARGIN);
}
