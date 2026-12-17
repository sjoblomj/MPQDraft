/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// pluginsettingsdialog.h : Lets the user set a new-style plugin's settings,
// drawn from what the plugin declares in its description.

#ifndef PLUGINSETTINGSDIALOG_H
#define PLUGINSETTINGSDIALOG_H

#include <QByteArray>
#include <QDialog>
#include <QList>
#include <functional>
#include "core/PluginDescription.h"
#include "core/PluginManager.h"

class QLabel;
class QWidget;

class PluginSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // Checks values when the user presses OK. Returns an empty string if
    // they're fine, or else what's wrong, which keeps the dialog open.
    typedef std::function<QString(const PluginManager::SettingValues &)> Validator;

    // Starts with the values given, and the defaults of settings without one
    PluginSettingsDialog(const QString &pluginName, const std::vector<PluginSetting> &settings,
                         const PluginManager::SettingValues &values, Validator validator, QWidget *parent = nullptr);

    // Shows the plugin's image above the settings, smaller if it's large, or
    // why it can't be shown. It's from the plugin, so it may be anything.
    void showImage(const QByteArray &png);

    // A value for every setting, in UTF-8, also for those that are greyed, so
    // they're kept. File settings are full paths.
    PluginManager::SettingValues values() const;

    // How a setting's value is shown to the user, such as "Yes" or a choice's label
    static QString displayValue(const PluginSetting &setting, const std::string &value);

public slots:
    void accept() override;

private:
    // Greys the settings that can't be used with the values of those they depend on
    void updateEnabled();

    std::vector<PluginSetting> settings;
    QList<QWidget *> editors;  // One for each setting, in order
    QList<QLabel *> labels;    // Likewise
    QList<QWidget *> rows;     // Likewise: the editor, or what it's in with its Browse button
    Validator validator;
};

#endif // PLUGINSETTINGSDIALOG_H
