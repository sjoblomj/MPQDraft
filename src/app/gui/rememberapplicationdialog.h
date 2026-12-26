/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// rememberapplicationdialog.h : The patch wizard's "Remember Application", for
// its custom tab: asks for the name and the icon to save the program and the
// options given there under, so they're listed with the detected games. A
// supported game's name replaces that game's entry.

#ifndef REMEMBERAPPLICATIONDIALOG_H
#define REMEMBERAPPLICATIONDIALOG_H

#include <QDialog>
#include <QStringList>
#include "app/gui/helpers/appsettings.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

class RememberApplicationDialog : public QDialog
{
    Q_OBJECT

public:
    // For the program, with its options, as the custom tab has them. Its name
    // starts out as the one it has, which may be empty. Before one listed with
    // the detected games under listedNames is replaced, the user is asked.
    explicit RememberApplicationDialog(const AppSettings::RememberedApplication &program,
                                       const QStringList &listedNames = QStringList(), QWidget *parent = nullptr);

    // Asks first if one is listed under the name
    void accept() override;

    // The application as it's to be remembered, with the name and the icon entered
    AppSettings::RememberedApplication application() const;

private:
    // Whether there's a name, the program is a file, and the icon, if any, is one
    bool canSave() const;
    // Checks again whether it can be saved, as when what's entered changes
    void validate();
    // Shows the user's own icon, or else the supported game's, or else the program's
    void showIcon();
    void onBrowseIconClicked();

    AppSettings::RememberedApplication program;
    QStringList listedNames;

    QComboBox *appNameCombo;
    QLabel *imageLabel;
    QLineEdit *iconPathEdit;
    QPushButton *browseIconButton;
    QPushButton *saveButton;
};

#endif // REMEMBERAPPLICATIONDIALOG_H
