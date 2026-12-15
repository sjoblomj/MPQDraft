/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Widgets and images that both wizards draw the same way

#ifndef WIZARDWIDGETS_H
#define WIZARDWIDGETS_H

#include <QPixmap>
#include <QString>

class QLabel;
class QLineEdit;
class QWidget;

// A round "?" beside an option, which explains it in its tooltip
QLabel *createHelpLabel(const QString &toolTip, QWidget *parent);

// Marks a field as wrong, red and with the problem in its tooltip, or with no
// problem, as right
void markField(QLineEdit *field, const QString &problem);

// Why the path isn't a file there, or an empty string if it is
QString fileProblem(const QString &path);

// The image in the file, at this size at most, or a null one if it has none
QPixmap iconFileImage(const QString &path, int size);

// Why the path isn't an image file to use as an icon, or an empty string if it is
QString iconFileProblem(const QString &path);

// The file dialogs' filter for such images: only types that MPQDraft can read
// with the Qt image plugins it's built with (see import_image_plugins in
// CMakeLists.txt)
QString iconFilesFilter();

// The wizards' sidebar: the image in a grey frame, 10 pixels inside it, with 25
// pixels at its sides and verticalMargin above and below
QPixmap framedSidebarPixmap(const QPixmap &image, int verticalMargin);

#endif // WIZARDWIDGETS_H
