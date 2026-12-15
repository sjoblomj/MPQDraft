/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// quicklaunchwidget.h : The quick launches on the patch wizard's first page, in
// a group box: what the user saved on the last page, to start again at once.
// With none saved, it's hidden.

#ifndef QUICKLAUNCHWIDGET_H
#define QUICKLAUNCHWIDGET_H

#include <QGroupBox>
#include "app/gui/helpers/appsettings.h"

class QComboBox;
class QLabel;
class QPushButton;

class QuickLaunchWidget : public QGroupBox
{
    Q_OBJECT

public:
    explicit QuickLaunchWidget(QWidget *parent = nullptr);

    // Lists the saved launches anew, and looks for their files again. Selects the
    // one by this name, or else the one that was selected, if it's still there.
    void reload(const QString &select = QString());

signals:
    // The user wants the launch started. All its files are there.
    void launchRequested(const AppSettings::QuickLaunch &launch);

protected:
    // White inside its frame, as the tabs on the next page are
    void paintEvent(QPaintEvent *event) override;

private:
    void showSelected();
    void onLaunchClicked();
    void onRemoveClicked();
    const AppSettings::QuickLaunch *selected() const;

    QList<AppSettings::QuickLaunch> launches;   // As the dropdown lists them
    QComboBox *combo;
    QPushButton *launchButton;
    QPushButton *removeButton;
    QLabel *summary;
};

#endif // QUICKLAUNCHWIDGET_H
