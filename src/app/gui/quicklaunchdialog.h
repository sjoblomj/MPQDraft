/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// quicklaunchdialog.h : Asks for the name and the icon of a quick launch that's
// about to be saved

#ifndef QUICKLAUNCHDIALOG_H
#define QUICKLAUNCHDIALOG_H

#include <QDialog>
#include "app/gui/helpers/appsettings.h"

class QLabel;
class QLineEdit;
class QPushButton;

class QuickLaunchDialog : public QDialog
{
    Q_OBJECT

public:
    // For the launch, which has everything but a name and an icon of its own.
    // Its name starts out as its game's.
    explicit QuickLaunchDialog(const AppSettings::QuickLaunch &launch, QWidget *parent = nullptr);

    // The launch as it's to be saved, with the name and the icon entered
    AppSettings::QuickLaunch quickLaunch() const;

    // Asks first if another is saved under the name
    void accept() override;

private:
    void validate();
    void onBrowseClicked();

    AppSettings::QuickLaunch launch;
    QLineEdit *nameEdit;
    QLineEdit *iconEdit;
    QLabel *iconLabel;
    QPushButton *saveButton;
};

#endif // QUICKLAUNCHDIALOG_H
