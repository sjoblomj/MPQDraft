/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "wizardwidgets.h"

#include <QColor>
#include <QCoreApplication>
#include <QFileInfo>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPen>

QLabel *createHelpLabel(const QString &toolTip, QWidget *parent)
{
    QLabel *help = new QLabel(" ? ", parent);
    help->setStyleSheet(
        "QLabel { background-color: #0079ff; color: white; border-radius: 10px; "
        "font-weight: bold; font-size: 12px; padding: 2px; min-width: 16px; "
        "max-width: 16px; min-height: 16px; max-height: 16px; "
        "qproperty-alignment: AlignCenter; }");
    help->setToolTip(toolTip);
    help->setCursor(Qt::WhatsThisCursor);
    return help;
}

void markField(QLineEdit *field, const QString &problem)
{
    field->setStyleSheet(problem.isEmpty() ? QString() : QString("QLineEdit { border: 2px solid #ff6b6b; background-color: #ffe0e0; }"));
    field->setToolTip(problem);
}

QString fileProblem(const QString &path)
{
    const QFileInfo fileInfo(path);
    if (!fileInfo.exists()) {
        return QCoreApplication::translate("WizardWidgets", "File does not exist");
    }
    if (!fileInfo.isFile()) {
        return QCoreApplication::translate("WizardWidgets", "Path is not a file");
    }
    return QString();
}

QPixmap iconFileImage(const QString &path, int size)
{
    if (path.isEmpty() || !QFileInfo(path).isFile()) {
        return QPixmap();
    }
    return QIcon(path).pixmap(size, size);
}

QString iconFileProblem(const QString &path)
{
    const QString problem = fileProblem(path);
    if (problem.isEmpty() && iconFileImage(path, 64).isNull()) {
        return QCoreApplication::translate("WizardWidgets", "The file isn't an image MPQDraft can show");
    }
    return problem;
}

QString iconFilesFilter()
{
    // The types aren't part of the text, so that no translation can have others
    return QCoreApplication::translate("WizardWidgets", "Images (%1);;All Files (*.*)")
        .arg("*.png *.bmp *.svg *.ico");
}

QPixmap framedSidebarPixmap(const QPixmap &image, int verticalMargin)
{
    const int innerMargin = 10;  // Between the frame and the image
    const int sideMargin = 25;   // Between the edge and the frame, at the sides
    const int frameWidth = 1;

    const int frameRectWidth  = image.width()  + innerMargin * 2 + frameWidth * 2;
    const int frameRectHeight = image.height() + innerMargin * 2 + frameWidth * 2;

    QPixmap sidebar(frameRectWidth + sideMargin * 2, frameRectHeight + verticalMargin * 2);
    sidebar.fill(Qt::transparent);
    QPainter painter(&sidebar);
    painter.setRenderHint(QPainter::Antialiasing, false);

    // Light grey inside the frame
    painter.fillRect(sideMargin + frameWidth, verticalMargin + frameWidth,
                     frameRectWidth - frameWidth * 2, frameRectHeight - frameWidth * 2,
                     QColor(200, 200, 200));

    // The frame, in dark grey
    painter.setPen(QPen(QColor(100, 100, 100), frameWidth));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(sideMargin, verticalMargin, frameRectWidth - 1, frameRectHeight - 1);

    painter.drawPixmap(sideMargin + frameWidth + innerMargin, verticalMargin + frameWidth + innerMargin, image);
    painter.end();
    return sidebar;
}
