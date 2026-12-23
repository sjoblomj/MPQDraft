/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// rememberapplicationwidget.h : The patch wizard's "Remember Application", on
// its custom tab: saves the program and options given there under a name, so
// they're listed with the detected games. A supported game's name replaces
// that game's entry.

#ifndef REMEMBERAPPLICATIONWIDGET_H
#define REMEMBERAPPLICATIONWIDGET_H

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class PatchOptionsWidget;

class RememberApplicationWidget : public QWidget
{
    Q_OBJECT

public:
    // Saves the program in programPath, started with options. Both stay the
    // page's.
    RememberApplicationWidget(QLineEdit *programPath, PatchOptionsWidget *options, QWidget *parent = nullptr);

    QString applicationName() const;
    void setApplicationName(const QString &name);

    // Whether there's a name, the program is a file, and the icon, if any, is one
    bool canSave() const;
    // Checks again whether it can be saved, as when what's entered changes,
    // which the page calls once it has set the program with signals blocked
    void validate();
    // Remembers the application, if it can be saved
    bool save();

signals:
    // The application was remembered, under this name
    void saved(const QString &name);

private:
    // Asks for an icon of the user's own unless a supported game is named
    void onNameChanged(const QString &name);
    // Shows the supported game's icon, or else the user's own, or else the program's
    void showIcon();
    void onBrowseIconClicked();

    QLineEdit *programPath;
    PatchOptionsWidget *options;

    QComboBox *appNameCombo;
    QLabel *imageLabel;
    QLabel *iconPathLabel;
    QLineEdit *iconPathEdit;
    QPushButton *browseIconButton;
    QPushButton *saveButton;
};

#endif // REMEMBERAPPLICATIONWIDGET_H
