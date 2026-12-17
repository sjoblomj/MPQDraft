/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// pluginselection.h : The plugins listed for a patch or a SEMPQ, which of them
// are ticked, and their settings. It loads them, and checks whether they can be
// used, without any widgets: the plugin page shows one, and each quick launch
// has one of its own.

#ifndef PLUGINSELECTION_H
#define PLUGINSELECTION_H

#include <QCoreApplication>
#include <QList>
#include <QPair>
#include <QScopedPointer>
#include <QString>
#include <QTemporaryDir>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "app/gui/helpers/appsettings.h"
#include "app/gui/helpers/pluginlist.h"
#include "core/PluginManager.h"

class PluginSelection
{
    Q_DECLARE_TR_FUNCTIONS(PluginSelection)

public:
    // For a SEMPQ, only the games the plugins are for are checked, and not the
    // program, as players may have another version of it
    explicit PluginSelection(bool forSEMPQ = false) : forSEMPQ(forSEMPQ) {}

    const PluginList &list() const { return plugins; }
    // What's known of a plugin that loaded, or null
    const PluginInfo *info(const QString &path) const;

    // Loads a plugin and lists it, in its place if it's listed, also if it
    // can't be loaded, which returns false, with why in error
    bool load(const QString &path, bool wanted, QString &error);
    // Adds a plugin the user picked, ticked. One that's listed is ticked in its
    // place, after trying again to load it if it isn't loaded.
    bool add(const QString &path, QString &error);
    // Lists the plugins that were remembered. One that's missing, can't be
    // loaded, or crashed MPQDraft, is listed as that, and keeps its tick for
    // when it's back.
    void restore(const QList<AppSettings::PluginEntry> &entries);
    void remove(int row);
    void setWanted(int row, bool wanted) { plugins.setWanted(row, wanted); }

    // Every plugin, as restore takes them
    QList<AppSettings::PluginEntry> entries() const;
    QList<AppSettings::PluginEntry> tickedEntries() const;
    // The ticked plugins' paths, in the system code page
    std::vector<std::string> tickedPaths() const;

    // Whether the plugin crashed MPQDraft as it was loaded. Loading a plugin can
    // run its code, so its path is remembered while it's loaded. If it's still
    // remembered the next time, MPQDraft crashed, and the plugin is only loaded
    // again when the user adds it again.
    static bool hasCrashed(const QString &path);

    // The values the user gave a plugin's settings. Those without one get their defaults.
    PluginManager::SettingValues settingValues(const QString &path) const;
    void setSettingValues(const QString &path, const PluginManager::SettingValues &values);
    // What's wrong with the values, if anything
    QString settingsProblem(const QString &path, const PluginManager::SettingValues &values) const;
    // The image a plugin has for above its settings, as ReadPluginImage gives it
    bool image(const QString &path, std::string &data) const;
    // Shows an old-style plugin's own dialog
    bool configure(const QString &path, void *window);

    // Gives what the plugins will be used with
    void setReadinessInput(std::function<PluginManager::ReadinessInput()> provider) { inputProvider = provider; }
    // Works out which plugins can be used with that. No plugin is loaded for it.
    void updateCompatibility() { updateCompatibility(false); }
    // Why the ticked plugins can't be used together, if they can't, as far as it
    // can be told without loading any
    CoreMessage problem() const;

    // What came of preparing the ticked plugins to be used
    struct Outcome {
        enum State {
            Ready,     // They can be used
            Warned,    // They can be used, but warn, in messages
            Refused,   // Those in refused can't be used with the program, and have lost their ticks
            Failed,    // They can't be used, with why in error
            NotReady   // They say in messages why they can't be used
        };
        State state = Ready;
        // Each plugin's name, and the plugin's own reason, if it gave one
        QList<QPair<QString, QString>> refused;
        QString error;
        bool isOnePluginsError = false;   // Rather than one of the whole selection
        std::vector<PluginManager::ReadinessMessage> messages;
    };
    // Loads the ticked plugins, asks them whether they're ready, and makes their
    // modules. New-style plugins are unloaded again after.
    Outcome prepare();
    // The modules prepare made, or made now if anything has changed since.
    // Returns false with why in error if they can't be made. The files some of
    // them are in last as long as this.
    bool modules(std::vector<MPQDRAFTPLUGINMODULE> &modules, QString &error);

private:
    void updateCompatibility(bool loadTicked);
    PluginManager::ReadinessInput readinessInput() const;
    bool prepareTicked(PluginManager::Preparation &result, QString &error);

    const bool forSEMPQ;
    PluginList plugins;
    mutable PluginManager manager;   // validateSelection isn't const, as it can load plugins
    // By the plugin's path in the system code page
    std::map<std::string, PluginManager::SettingValues> values;
    std::function<PluginManager::ReadinessInput()> inputProvider;
    // Holds the files that carry the plugins' settings
    QScopedPointer<QTemporaryDir> settingsFolder;

    // What prepare last made, and the plugins and settings it was for
    PluginManager::Preparation prepared;
    std::vector<std::string> preparedPaths;
    std::map<std::string, PluginManager::SettingValues> preparedValues;
    bool isPrepared = false;
};

#endif // PLUGINSELECTION_H
