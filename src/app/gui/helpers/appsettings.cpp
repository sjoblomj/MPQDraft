/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/helpers/appsettings.h"
#include <QDir>
#include <QFileInfo>
#include <QSettings>

// Every key, as the settings have them
static const char *const LANGUAGE_KEY = "language";
static const char *const CUSTOM_APPLICATIONS_GROUP = "CustomApplications";
static const char *const PATCH_TARGET_GROUP = "PatchWizard/Target";
static const char *const PATCH_MPQ_GROUP = "PatchWizard/MPQ";
static const char *const PATCH_PLUGIN_GROUP = "PatchWizard/Plugin";
static const char *const QUICK_LAUNCHES_GROUP = "PatchWizard/QuickLaunches";
// Outside their group, which is written anew with every change to them
static const char *const SELECTED_QUICK_LAUNCH_KEY = "PatchWizard/selectedQuickLaunch";
static const char *const SEMPQ_SETTINGS_GROUP = "SEMPQWizard/Settings";
static const char *const SEMPQ_TARGET_GROUP = "SEMPQWizard/Target";
static const char *const SEMPQ_PLUGIN_GROUP = "SEMPQWizard/Plugin";
static const char *const LOADING_PLUGIN_KEY = "PluginCrashes/loading";
static const char *const CRASHED_PLUGINS_KEY = "PluginCrashes/crashed";

static QString folderKey(AppSettings::Folder folder)
{
    switch (folder) {
        case AppSettings::Folder::PatchCustomTarget: return "PatchWizard/Directories/customTarget";
        case AppSettings::Folder::RememberedAppIcon: return "PatchWizard/Directories/rememberAppIcon";
        case AppSettings::Folder::QuickLaunchIcon:   return "PatchWizard/Directories/quickLaunchIcon";
        case AppSettings::Folder::SEMPQMPQ:          return "SEMPQWizard/Directories/mpq";
        case AppSettings::Folder::SEMPQOutput:       return "SEMPQWizard/Directories/output";
        case AppSettings::Folder::SEMPQIcon:         return "SEMPQWizard/Directories/icon";
        case AppSettings::Folder::SEMPQCustomTarget: return "SEMPQWizard/Directories/customTarget";
    }
    return QString();
}

// Remembered applications are kept under their names, which QSettings would
// split into groups at a slash or backslash. Those, and the % that escapes
// them, are stored escaped.
static QString applicationGroup(const QString &appName)
{
    QString group = appName;
    group.replace("%", "%25").replace("/", "%2F").replace("\\", "%5C");
    return group;
}

static QString applicationName(const QString &group)
{
    QString name = group;
    name.replace("%2F", "/", Qt::CaseInsensitive).replace("%5C", "\\", Qt::CaseInsensitive).replace("%25", "%");
    return name;
}

// What's kept in the settings' current group, for each thing that has one

static AppSettings::RememberedApplication readApplication(const QSettings &settings)
{
    AppSettings::RememberedApplication application;
    application.executablePath = settings.value("executablePath").toString();
    application.iconPath = settings.value("iconPath").toString();
    application.parameters = settings.value("parameters").toString();
    application.extendedRedir = settings.value("extendedRedir", defaultExtendedRedir(nullptr)).toBool();
    application.shuntCount = settings.value("shuntCount", 0).toInt();
    application.noSpawning = settings.value("noSpawning", false).toBool();
    return application;
}

static void writeApplication(QSettings &settings, const AppSettings::RememberedApplication &application)
{
    settings.setValue("executablePath", application.executablePath);
    settings.setValue("parameters", application.parameters);
    settings.setValue("shuntCount", application.shuntCount);
    settings.setValue("extendedRedir", application.extendedRedir);
    settings.setValue("noSpawning", application.noSpawning);
    if (!application.iconPath.isEmpty()) {
        settings.setValue("iconPath", application.iconPath);
    } else {
        settings.remove("iconPath");
    }
}

// By their places, until the first that isn't there
static QList<AppSettings::PluginEntry> readPlugins(QSettings &settings)
{
    QList<AppSettings::PluginEntry> plugins;
    settings.beginGroup("plugins");
    for (int i = 0; ; ++i) {
        settings.beginGroup(QString::number(i));
        if (!settings.contains("path")) {
            settings.endGroup();
            break;
        }
        AppSettings::PluginEntry entry;
        entry.path = settings.value("path").toString();
        entry.checked = settings.value("checked", true).toBool();
        settings.beginGroup("settings");
        for (const QString &name : settings.childKeys()) {
            entry.settings[name.toStdString()] = settings.value(name).toString().toStdString();
        }
        settings.endGroup();
        settings.endGroup();
        plugins << entry;
    }
    settings.endGroup();
    return plugins;
}

static void writePlugins(QSettings &settings, const QList<AppSettings::PluginEntry> &plugins)
{
    settings.remove("plugins");
    settings.beginGroup("plugins");
    for (int i = 0; i < plugins.size(); ++i) {
        const AppSettings::PluginEntry &entry = plugins[i];
        settings.beginGroup(QString::number(i));
        settings.setValue("path", entry.path);
        settings.setValue("checked", entry.checked);
        settings.beginGroup("settings");
        for (const auto &value : entry.settings) {
            settings.setValue(QString::fromStdString(value.first), QString::fromStdString(value.second));
        }
        settings.endGroup();
        settings.endGroup();
    }
    settings.endGroup();
}

static void writeQuickLaunches(const QList<AppSettings::QuickLaunch> &launches)
{
    QSettings settings;
    settings.remove(QUICK_LAUNCHES_GROUP);
    settings.beginGroup(QUICK_LAUNCHES_GROUP);
    for (int i = 0; i < launches.size(); ++i) {
        const AppSettings::QuickLaunch &launch = launches[i];
        settings.beginGroup(QString::number(i));
        settings.setValue("name", launch.name);
        settings.setValue("iconPath", launch.iconPath);
        settings.beginGroup("program");
        settings.setValue("name", launch.program.name);
        writeApplication(settings, launch.program);
        settings.endGroup();
        settings.beginGroup("mpqs");
        for (int j = 0; j < launch.mpqs.size(); ++j) {
            settings.setValue(QString::number(j), launch.mpqs[j]);
        }
        settings.endGroup();
        writePlugins(settings, launch.plugins);
        settings.endGroup();
    }
    settings.endGroup();
}

namespace AppSettings
{

QString language()
{
    return QSettings().value(LANGUAGE_KEY).toString();
}

void setLanguage(const QString &code)
{
    QSettings().setValue(LANGUAGE_KEY, code);
}

QString lastFolder(Folder folder)
{
    return QSettings().value(folderKey(folder), QString()).toString();
}

void setLastFolderOf(Folder folder, const QString &filePath)
{
    QSettings().setValue(folderKey(folder), QFileInfo(filePath).absolutePath());
}

QList<RememberedApplication> rememberedApplications()
{
    QList<RememberedApplication> applications;
    QSettings settings;
    settings.beginGroup(CUSTOM_APPLICATIONS_GROUP);
    for (const QString &group : settings.childGroups()) {
        settings.beginGroup(group);
        RememberedApplication application = readApplication(settings);
        application.name = applicationName(group);
        settings.endGroup();
        applications << application;
    }
    settings.endGroup();
    return applications;
}

void rememberApplication(const RememberedApplication &application)
{
    QSettings settings;
    settings.beginGroup(CUSTOM_APPLICATIONS_GROUP);
    settings.beginGroup(applicationGroup(application.name));
    writeApplication(settings, application);
    settings.endGroup();
    settings.endGroup();
}

void forgetApplication(const QString &name)
{
    QSettings settings;
    settings.beginGroup(CUSTOM_APPLICATIONS_GROUP);
    settings.remove(applicationGroup(name));
    settings.endGroup();
}

PatchTargetPage patchTargetPage()
{
    QSettings settings;
    settings.beginGroup(PATCH_TARGET_GROUP);
    PatchTargetPage page;
    page.currentTab = settings.value("currentTab", 0).toInt();
    page.selectedGame = settings.value("selectedGame", "").toString();
    page.customTargetPath = settings.value("customTargetPath", "").toString();
    page.customParameters = settings.value("customParameters", "").toString();
    page.customExtendedRedir = settings.value("customExtendedRedir", defaultExtendedRedir(nullptr)).toBool();
    page.customShuntCount = settings.value("customShuntCount", 0).toInt();
    page.customNoSpawning = settings.value("customNoSpawning", false).toBool();
    settings.endGroup();
    return page;
}

void setPatchTargetPage(const PatchTargetPage &page)
{
    QSettings settings;
    settings.beginGroup(PATCH_TARGET_GROUP);
    settings.setValue("currentTab", page.currentTab);
    settings.setValue("customTargetPath", page.customTargetPath);
    settings.setValue("customParameters", page.customParameters);
    settings.setValue("customExtendedRedir", page.customExtendedRedir);
    settings.setValue("customShuntCount", page.customShuntCount);
    settings.setValue("customNoSpawning", page.customNoSpawning);
    if (!page.selectedGame.isEmpty()) {
        settings.setValue("selectedGame", page.selectedGame);
    }
    settings.endGroup();
}

MPQPage mpqPage()
{
    QSettings settings;
    settings.beginGroup(PATCH_MPQ_GROUP);
    MPQPage page;
    page.lastDirectory = settings.value("lastDirectory", QDir::currentPath()).toString();

    // By their places, until the first that isn't there
    settings.beginGroup("mpqs");
    for (int i = 0; ; ++i) {
        settings.beginGroup(QString::number(i));
        if (!settings.contains("path")) {
            settings.endGroup();
            break;
        }
        MPQEntry entry;
        entry.path = settings.value("path").toString();
        entry.folder = settings.value("folder", false).toBool();
        if (entry.folder) {
            settings.beginGroup("files");
            for (int j = 0; settings.contains(QString::number(j) + "/path"); ++j) {
                entry.files << qMakePair(settings.value(QString::number(j) + "/path").toString(),
                                         settings.value(QString::number(j) + "/checked", false).toBool());
            }
            settings.endGroup();
        } else {
            entry.checked = settings.value("checked", true).toBool();
        }
        settings.endGroup();
        page.mpqs << entry;
    }
    settings.endGroup();
    settings.endGroup();
    return page;
}

void setMPQPage(const MPQPage &page)
{
    QSettings settings;
    settings.beginGroup(PATCH_MPQ_GROUP);
    settings.setValue("lastDirectory", page.lastDirectory);

    // The old list goes first, as a shorter one leaves nothing of it behind
    settings.remove("mpqs");
    settings.beginGroup("mpqs");
    for (int i = 0; i < page.mpqs.size(); ++i) {
        const MPQEntry &entry = page.mpqs[i];
        settings.beginGroup(QString::number(i));
        settings.setValue("path", entry.path);
        if (entry.folder) {
            settings.setValue("folder", true);
            settings.beginGroup("files");
            for (int j = 0; j < entry.files.size(); ++j) {
                settings.beginGroup(QString::number(j));
                settings.setValue("path", entry.files[j].first);
                settings.setValue("checked", entry.files[j].second);
                settings.endGroup();
            }
            settings.endGroup();
        } else {
            settings.setValue("checked", entry.checked);
        }
        settings.endGroup();
    }
    settings.endGroup();
    settings.endGroup();
}

PluginPage pluginPage(Wizard wizard)
{
    QSettings settings;
    settings.beginGroup(wizard == Wizard::SEMPQ ? SEMPQ_PLUGIN_GROUP : PATCH_PLUGIN_GROUP);
    PluginPage page;
    page.lastDirectory = settings.value("lastDirectory", QDir::currentPath()).toString();
    page.plugins = readPlugins(settings);
    settings.endGroup();
    return page;
}

void setPluginPage(Wizard wizard, const PluginPage &page)
{
    QSettings settings;
    settings.beginGroup(wizard == Wizard::SEMPQ ? SEMPQ_PLUGIN_GROUP : PATCH_PLUGIN_GROUP);
    settings.setValue("lastDirectory", page.lastDirectory);
    writePlugins(settings, page.plugins);
    settings.endGroup();
}

bool isSameQuickLaunch(const QString &name, const QString &other)
{
    return name.compare(other, Qt::CaseInsensitive) == 0;
}

QList<QuickLaunch> quickLaunches()
{
    QList<QuickLaunch> launches;
    QSettings settings;
    settings.beginGroup(QUICK_LAUNCHES_GROUP);
    for (int i = 0; settings.contains(QString::number(i) + "/name"); ++i) {
        settings.beginGroup(QString::number(i));
        QuickLaunch launch;
        launch.name = settings.value("name").toString();
        launch.iconPath = settings.value("iconPath").toString();
        settings.beginGroup("program");
        launch.program = readApplication(settings);
        launch.program.name = settings.value("name").toString();
        settings.endGroup();
        settings.beginGroup("mpqs");
        for (int j = 0; settings.contains(QString::number(j)); ++j) {
            launch.mpqs << settings.value(QString::number(j)).toString();
        }
        settings.endGroup();
        launch.plugins = readPlugins(settings);
        settings.endGroup();
        launches << launch;
    }
    settings.endGroup();
    return launches;
}

void saveQuickLaunch(const QuickLaunch &launch)
{
    QList<QuickLaunch> launches = quickLaunches();
    for (QuickLaunch &saved : launches) {
        if (isSameQuickLaunch(saved.name, launch.name)) {
            saved = launch;
            writeQuickLaunches(launches);
            return;
        }
    }
    writeQuickLaunches(launches << launch);
}

void removeQuickLaunch(const QString &name)
{
    QList<QuickLaunch> launches = quickLaunches();
    for (int i = launches.size() - 1; i >= 0; --i) {
        if (isSameQuickLaunch(launches[i].name, name)) {
            launches.removeAt(i);
        }
    }
    writeQuickLaunches(launches);
}

QString selectedQuickLaunch()
{
    return QSettings().value(SELECTED_QUICK_LAUNCH_KEY).toString();
}

void setSelectedQuickLaunch(const QString &name)
{
    QSettings().setValue(SELECTED_QUICK_LAUNCH_KEY, name);
}

QStringList crashedPlugins()
{
    return QSettings().value(CRASHED_PLUGINS_KEY).toStringList();
}

void setCrashedPlugins(const QStringList &paths)
{
    QSettings settings;
    if (paths.isEmpty()) {
        settings.remove(CRASHED_PLUGINS_KEY);
    } else {
        settings.setValue(CRASHED_PLUGINS_KEY, paths);
    }
}

QString loadingPlugin()
{
    return QSettings().value(LOADING_PLUGIN_KEY).toString();
}

void setLoadingPlugin(const QString &path)
{
    QSettings settings;
    if (path.isEmpty()) {
        settings.remove(LOADING_PLUGIN_KEY);
    } else {
        settings.setValue(LOADING_PLUGIN_KEY, path);
    }
    settings.sync();
}

SEMPQSettingsPage sempqSettingsPage()
{
    QSettings settings;
    settings.beginGroup(SEMPQ_SETTINGS_GROUP);
    SEMPQSettingsPage page;
    page.sempqName = settings.value("sempqName", "").toString();
    page.mpqPath = settings.value("mpqPath", "").toString();
    page.iconPath = settings.value("iconPath", "").toString();
    page.outputPath = settings.value("outputPath", "").toString();
    settings.endGroup();
    return page;
}

void setSEMPQSettingsPage(const SEMPQSettingsPage &page)
{
    QSettings settings;
    settings.beginGroup(SEMPQ_SETTINGS_GROUP);
    settings.setValue("sempqName", page.sempqName);
    settings.setValue("mpqPath", page.mpqPath);
    settings.setValue("iconPath", page.iconPath);
    settings.setValue("outputPath", page.outputPath);
    settings.endGroup();
}

SEMPQTargetPage sempqTargetPage()
{
    QSettings settings;
    settings.beginGroup(SEMPQ_TARGET_GROUP);
    SEMPQTargetPage page;
    page.currentTab = settings.value("currentTab", 0).toInt();
    page.selectedGame = settings.value("selectedGame", "").toString();
    page.customRegKey = settings.value("customRegKey", "").toString();
    page.customRegValue = settings.value("customRegValue", "").toString();
    page.customRegExe = settings.value("customRegExe", "").toString();
    page.customRegTargetFile = settings.value("customRegTargetFile", "").toString();
    page.customRegShuntCount = settings.value("customRegShuntCount", 0).toInt();
    page.customRegIsFullPath = settings.value("customRegIsFullPath", false).toBool();
    page.customRegNoSpawning = settings.value("customRegNoSpawning", false).toBool();
    page.customRegParameters = settings.value("customRegParameters", "").toString();
    page.customRegExtendedRedir = settings.value("customRegExtendedRedir", defaultExtendedRedir(nullptr)).toBool();
    page.customTargetPath = settings.value("customTargetPath", "").toString();
    page.customTargetShuntCount = settings.value("customTargetShuntCount", 0).toInt();
    page.customTargetNoSpawning = settings.value("customTargetNoSpawning", false).toBool();
    page.customTargetParameters = settings.value("customTargetParameters", "").toString();
    page.customTargetExtendedRedir = settings.value("customTargetExtendedRedir", defaultExtendedRedir(nullptr)).toBool();
    settings.endGroup();
    return page;
}

void setSEMPQTargetPage(const SEMPQTargetPage &page)
{
    QSettings settings;
    settings.beginGroup(SEMPQ_TARGET_GROUP);
    settings.setValue("currentTab", page.currentTab);
    if (!page.selectedGame.isEmpty()) {
        settings.setValue("selectedGame", page.selectedGame);
    }
    settings.setValue("customRegKey", page.customRegKey);
    settings.setValue("customRegValue", page.customRegValue);
    settings.setValue("customRegExe", page.customRegExe);
    settings.setValue("customRegTargetFile", page.customRegTargetFile);
    settings.setValue("customRegShuntCount", page.customRegShuntCount);
    settings.setValue("customRegIsFullPath", page.customRegIsFullPath);
    settings.setValue("customRegNoSpawning", page.customRegNoSpawning);
    settings.setValue("customRegParameters", page.customRegParameters);
    settings.setValue("customRegExtendedRedir", page.customRegExtendedRedir);
    settings.setValue("customTargetPath", page.customTargetPath);
    settings.setValue("customTargetShuntCount", page.customTargetShuntCount);
    settings.setValue("customTargetNoSpawning", page.customTargetNoSpawning);
    settings.setValue("customTargetParameters", page.customTargetParameters);
    settings.setValue("customTargetExtendedRedir", page.customTargetExtendedRedir);
    settings.endGroup();
}

void clear()
{
    QSettings().clear();
}

}
