/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/helpers/pathlabel.h"
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QMenu>

PathLabel::PathLabel(QWidget *parent)
    : QLabel(parent)
{
    setTextFormat(Qt::PlainText);
    setTextInteractionFlags(Qt::NoTextInteraction);
    // Shrinks with its window, as its text is cut short to fit
    setMinimumWidth(1);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
}

void PathLabel::setPath(const QString &path)
{
    fullPath = path;
    updateText();
}

QMenu *PathLabel::createContextMenu()
{
    if (fullPath.isEmpty()) {
        return nullptr;
    }
    QMenu *menu = new QMenu(this);
    const QString path = fullPath;
    connect(menu->addAction(tr("Copy path")), &QAction::triggered, menu, [path]() {
        QApplication::clipboard()->setText(path);
    });
    return menu;
}

void PathLabel::resizeEvent(QResizeEvent *event)
{
    QLabel::resizeEvent(event);
    updateText();
}

void PathLabel::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu *menu = createContextMenu();
    if (!menu) {
        return;
    }
    menu->exec(event->globalPos());
    delete menu;
}

void PathLabel::updateText()
{
    const QString shown = fontMetrics().elidedText(fullPath, Qt::ElideMiddle, contentsRect().width());
    setText(shown);
    setToolTip(shown == fullPath ? QString() : fullPath);
}
