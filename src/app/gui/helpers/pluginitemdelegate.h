/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Draws the plugin page's rows: text of several lines, wrapped to the list's
// width, with the plugin's name at its start in bold, and why it can't be used
// in red. Qt's own delegate draws all of the text alike.

#ifndef PLUGINITEMDELEGATE_H
#define PLUGINITEMDELEGATE_H

#include <QStyledItemDelegate>

class PluginItemDelegate : public QStyledItemDelegate
{
	Q_OBJECT

public:
	// How many characters at the start of an item's text are bold
	static const int BoldLengthRole = Qt::UserRole + 1;
	// Where the part of an item's text that's red starts, and its length, or 0 for none
	static const int RedStartRole = Qt::UserRole + 2;
	static const int RedLengthRole = Qt::UserRole + 3;

	using QStyledItemDelegate::QStyledItemDelegate;

	void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

#endif // PLUGINITEMDELEGATE_H
