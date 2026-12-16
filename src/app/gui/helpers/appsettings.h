/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// appsettings.h : What the GUI remembers between runs, in one place, with its
// keys named once. The settings are kept by QSettings, under
// HKCU\Software\Team MoPaQ\MPQDraft. The pages read and write whole pages'
// worth at once, as the structures below, and the tests seed them the same way.
// A renamed key is a change here only, which is where a migration would go.

#ifndef APPSETTINGS_H
#define APPSETTINGS_H

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include <map>
#include <string>
#include "core/GameData.h"

namespace AppSettings
{
    // The language MPQDraft is shown in, as a code such as "sv", or empty
    QString language();
    void setLanguage(const QString &code);

    // The folders the file dialogs last showed, by what they're for
    enum class Folder {
        PatchCustomTarget,     // The patch wizard's program
        RememberedAppIcon,     // The icon of an application the patch wizard remembers
        QuickLaunchIcon,       // The icon of a quick launch
        SEMPQMPQ,              // The SEMPQ wizard's MPQ
        SEMPQOutput,           // Where the SEMPQ wizard saves the SEMPQ
        SEMPQIcon,             // The SEMPQ's icon
        SEMPQCustomTarget      // The SEMPQ wizard's program
    };
    QString lastFolder(Folder folder);
    // Remembers the folder the file is in
    void setLastFolderOf(Folder folder, const QString &filePath);

    // An application the user saved in the patch wizard, under its name
    struct RememberedApplication {
        QString name;
        QString executablePath;
        QString parameters;
        QString iconPath;          // Empty for none of its own
        bool extendedRedir = defaultExtendedRedir(nullptr);
        int shuntCount = 0;
        bool noSpawning = false;
    };
    QList<RememberedApplication> rememberedApplications();
    // Replaces one saved under the same name
    void rememberApplication(const RememberedApplication &application);
    void forgetApplication(const QString &name);

    // The patch wizard's first page
    struct PatchTargetPage {
        int currentTab = 0;
        QString selectedGame;      // Empty if none is selected; kept as it was if none is when saved
        QString customTargetPath;
        QString customParameters;
        bool customExtendedRedir = defaultExtendedRedir(nullptr);
        int customShuntCount = 0;
        bool customNoSpawning = false;
    };
    PatchTargetPage patchTargetPage();
    void setPatchTargetPage(const PatchTargetPage &page);

    // The patch wizard's MPQs, in the order listed. A folder keeps its MPQs'
    // order and ticks.
    struct MPQEntry {
        QString path;
        bool checked = true;
        bool folder = false;
        QList<QPair<QString, bool>> files;   // A folder's MPQs, and whether each is ticked
    };
    struct MPQPage {
        QString lastDirectory;     // The current folder if none was
        QList<MPQEntry> mpqs;
    };
    MPQPage mpqPage();
    void setMPQPage(const MPQPage &page);

    // Each wizard's plugins, in the order listed, with the settings the user
    // gave them, by name
    enum class Wizard { Patch, SEMPQ };
    struct PluginEntry {
        QString path;
        bool checked = true;
        std::map<std::string, std::string> settings;
    };
    struct PluginPage {
        QString lastDirectory;     // The current folder if none was
        QList<PluginEntry> plugins;
    };
    PluginPage pluginPage(Wizard wizard);
    void setPluginPage(Wizard wizard, const PluginPage &page);

    // A game with the MPQs and plugins to patch it with, which the user saved in
    // the patch wizard, to start from its first page
    struct QuickLaunch {
        QString name;
        QString iconPath;                // The user's own, or empty for the program's
        RememberedApplication program;   // As the wizard showed it, whose icon may be one of MPQDraft's
        QStringList mpqs;                // The first has the highest priority
        QList<PluginEntry> plugins;      // All of them used
    };
    // Whether the names are the same quick launch's, which case doesn't tell apart
    bool isSameQuickLaunch(const QString &name, const QString &other);
    // In the order they were first saved
    QList<QuickLaunch> quickLaunches();
    // Replaces one saved under the same name, in its place
    void saveQuickLaunch(const QuickLaunch &launch);
    void removeQuickLaunch(const QString &name);
    // The name of the one last selected, which may have been removed since, or
    // empty if none was
    QString selectedQuickLaunch();
    void setSelectedQuickLaunch(const QString &name);

    // The plugins that crashed MPQDraft as they were loaded, which both wizards
    // share, and the one being loaded, which is written out at once, as MPQDraft
    // may not get to write it later (see PluginSelection::hasCrashed)
    QStringList crashedPlugins();
    void setCrashedPlugins(const QStringList &paths);
    QString loadingPlugin();
    // An empty path is that it's done
    void setLoadingPlugin(const QString &path);

    // The SEMPQ wizard's first page
    struct SEMPQSettingsPage {
        QString sempqName;
        QString mpqPath;
        QString iconPath;
        QString outputPath;
    };
    SEMPQSettingsPage sempqSettingsPage();
    void setSEMPQSettingsPage(const SEMPQSettingsPage &page);

    // The SEMPQ wizard's target page
    struct SEMPQTargetPage {
        int currentTab = 0;
        QString selectedGame;      // Kept as it was if none is selected when saved
        QString customRegKey;
        QString customRegValue;
        QString customRegExe;
        QString customRegTargetFile;
        int customRegShuntCount = 0;
        bool customRegIsFullPath = false;
        bool customRegNoSpawning = false;
        QString customRegParameters;
        bool customRegExtendedRedir = defaultExtendedRedir(nullptr);
        QString customTargetPath;
        int customTargetShuntCount = 0;
        bool customTargetNoSpawning = false;
        QString customTargetParameters;
        bool customTargetExtendedRedir = defaultExtendedRedir(nullptr);
    };
    SEMPQTargetPage sempqTargetPage();
    void setSEMPQTargetPage(const SEMPQTargetPage &page);

    // Forgets everything, as the tests start each from nothing
    void clear();
}

#endif // APPSETTINGS_H
