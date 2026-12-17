/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/helpers/pluginselection.h"
#include "app/gui/helpers/ansitext.h"
#include "app/gui/helpers/coremessagetext.h"
#include "app/gui/helpers/samepath.h"
#include <QFileInfo>
#include <algorithm>

// PluginManager knows plugins by their path in the system code page. One that
// can't be in it never loads, so its key isn't found.
static std::string pluginKey(const QString &path)
{
    std::string key;
    toAnsiPath(path, key);
    return key;
}

// --- Plugins that crashed MPQDraft ------------------------------------------

// Including the one being loaded when MPQDraft last ended
static QStringList crashedPlugins()
{
    QStringList crashed = AppSettings::crashedPlugins();
    const QString loading = AppSettings::loadingPlugin();
    if (!loading.isEmpty()) {
        crashed << loading;
        AppSettings::setCrashedPlugins(crashed);
        AppSettings::setLoadingPlugin(QString());
    }
    return crashed;
}

bool PluginSelection::hasCrashed(const QString &path)
{
    for (const QString &crashed : crashedPlugins()) {
        if (isSamePath(crashed, path)) {
            return true;
        }
    }
    return false;
}

static void forgetCrash(const QString &path)
{
    QStringList crashed = crashedPlugins();
    for (int i = crashed.size() - 1; i >= 0; --i) {
        if (isSamePath(crashed[i], path)) {
            crashed.removeAt(i);
        }
    }
    AppSettings::setCrashedPlugins(crashed);
}

// --- The list ---------------------------------------------------------------

const PluginInfo *PluginSelection::info(const QString &path) const
{
    return manager.getPluginInfo(pluginKey(path));
}

bool PluginSelection::load(const QString &path, bool wanted, QString &error)
{
    // The manager remembers a failure, which may have been put right
    if (plugins.find(path) >= 0) {
        manager.removePlugin(pluginKey(path));
    }

    error.clear();
    std::string ansiPath;
    bool loaded = toAnsiPath(path, ansiPath);
    if (loaded) {
        CoreMessage message;
        AppSettings::setLoadingPlugin(path);
        loaded = manager.addPlugin(ansiPath, message);
        AppSettings::setLoadingPlugin(QString());
        error = coreMessageText(message);
    } else {
        error = unsupportedTextMessage(path);
    }
    const PluginInfo *info = loaded ? manager.getPluginInfo(ansiPath) : nullptr;
    if (!info) {
        plugins.list(PluginList::Row::of(path, PluginList::State::Failed, wanted));
        return false;
    }

    PluginList::Row row = PluginList::Row::of(path, PluginList::State::Loaded, wanted);
    row.oldStyle = info->description.id.empty();

    // With its version and its file, so two versions of a plugin can be told apart
    const QString fileName = QFileInfo(path).fileName();
    row.name = QString::fromStdString(info->strPluginName);
    if (row.name.isEmpty()) {
        row.name = fileName;
        row.heading = fileName;
    } else {
        row.heading = row.name;
        if (!info->description.version.empty()) {
            row.heading = tr("%1 %2", "A plugin's name and version").arg(row.heading, QString::fromStdString(info->description.version));
        }
        row.heading = tr("%1 (%2)", "A plugin and its file name").arg(row.heading, fileName);
    }
    QStringList details;
    if (!info->description.author.empty()) {
        details << tr("By %1").arg(QString::fromStdString(info->description.author));
    }
    if (!info->description.description.empty()) {
        details << QString::fromStdString(info->description.description);
    }
    row.details = details.join("\n");
    plugins.list(row);
    return true;
}

bool PluginSelection::add(const QString &path, QString &error)
{
    if (plugins.needsLoading(path, true)) {
        forgetCrash(path);
        return load(path, true, error);
    }
    const int row = plugins.find(path);
    if (plugins.at(row).isTickable()) {
        plugins.setWanted(row, true);
    }
    return true;
}

void PluginSelection::restore(const QList<AppSettings::PluginEntry> &entries)
{
    manager.forgetRefusals();
    for (const AppSettings::PluginEntry &entry : entries) {
        const QString &path = entry.path;
        if (!entry.settings.empty()) {
            setSettingValues(path, entry.settings);
        }

        const int row = plugins.find(path);
        if (row >= 0 && !plugins.needsLoading(path, false)) {
            plugins.setWanted(row, entry.checked);
        } else if (!QFileInfo::exists(path)) {
            plugins.list(PluginList::Row::of(path, PluginList::State::Missing, entry.checked));
        } else if (hasCrashed(path)) {
            PluginList::Row crashed = PluginList::Row::of(path, PluginList::State::Crashed, entry.checked);
            crashed.oldStyle = true;  // New-style plugins aren't run as they're loaded
            plugins.list(crashed);
        } else {
            QString unused;
            load(path, entry.checked, unused);
        }
    }
}

void PluginSelection::remove(int row)
{
    const QString path = plugins.at(row).path;
    manager.removePlugin(pluginKey(path));
    forgetCrash(path);
    plugins.remove(row);
}

QList<AppSettings::PluginEntry> PluginSelection::entries() const
{
    QList<AppSettings::PluginEntry> entries;
    for (int i = 0; i < plugins.size(); ++i) {
        AppSettings::PluginEntry entry;
        entry.path = plugins.at(i).path;
        // A plugin that can't be used now keeps the tick the user gave it
        entry.checked = plugins.at(i).wanted;
        entry.settings = settingValues(entry.path);
        entries << entry;
    }
    return entries;
}

QList<AppSettings::PluginEntry> PluginSelection::tickedEntries() const
{
    QList<AppSettings::PluginEntry> ticked;
    const QList<AppSettings::PluginEntry> all = entries();
    for (int i = 0; i < plugins.size(); ++i) {
        if (plugins.at(i).isTicked()) {
            ticked << all[i];
        }
    }
    return ticked;
}

std::vector<std::string> PluginSelection::tickedPaths() const
{
    std::vector<std::string> paths;
    for (const QString &path : plugins.tickedPaths()) {
        paths.push_back(pluginKey(path));
    }
    return paths;
}

// --- Settings ---------------------------------------------------------------

PluginManager::SettingValues PluginSelection::settingValues(const QString &path) const
{
    const auto it = values.find(pluginKey(path));
    return it == values.end() ? PluginManager::SettingValues() : it->second;
}

void PluginSelection::setSettingValues(const QString &path, const PluginManager::SettingValues &given)
{
    values[pluginKey(path)] = given;
}

QString PluginSelection::settingsProblem(const QString &path, const PluginManager::SettingValues &given) const
{
    std::vector<std::pair<std::string, std::string>> resolved;
    std::vector<PluginManager::ReadinessMessage> messages;
    QStringList problems;
    if (!manager.resolveSettings(pluginKey(path), given, resolved, messages)) {
        for (const PluginManager::ReadinessMessage &message : messages) {
            problems << coreMessageText(message.text);
        }
    }
    return problems.join("\n");
}

bool PluginSelection::image(const QString &path, std::string &data) const
{
    return ReadPluginImage(pluginKey(path), data);
}

bool PluginSelection::configure(const QString &path, void *window)
{
    return manager.configurePlugin(pluginKey(path), window);
}

// --- Using the ticked plugins -------------------------------------------------

PluginManager::ReadinessInput PluginSelection::readinessInput() const
{
    PluginManager::ReadinessInput input = inputProvider ? inputProvider() : PluginManager::ReadinessInput();
    input.forSEMPQ = forSEMPQ;
    input.settings = values;
    return input;
}

void PluginSelection::updateCompatibility(bool loadTicked)
{
    const PluginManager::ReadinessInput input = readinessInput();
    const std::string program = forSEMPQ ? std::string() : input.targetPath;
    for (int i = 0; i < plugins.size(); ++i) {
        const PluginList::Row &row = plugins.at(i);
        if (row.state != PluginList::State::Loaded && row.state != PluginList::State::Incompatible) {
            continue;
        }
        const PluginManager::Compatibility compatibility = manager.checkCompatibility(
            pluginKey(row.path), input.gamesItMayBe(), program, loadTicked && row.isTicked());
        QStringList games;
        for (const std::string &game : compatibility.otherGames) {
            games << QString::fromStdString(game);
        }
        plugins.setCompatible(i, compatibility.compatible, compatibility.refusesProgram
            ? tr("can't be used with this program") : tr("only for %1").arg(games.join(", ")),
            coreMessageText(compatibility.refusal));
    }
}

CoreMessage PluginSelection::problem() const
{
    const PluginManager::ValidationResult result = manager.validateSelection(tickedPaths(), false);
    return result.valid ? CoreMessage() : result.errorMessage;
}

namespace {
// Unloads the new-style plugins once they've been asked, however that went
struct UnloadWhenDone
{
    PluginManager &manager;
    ~UnloadWhenDone() { manager.unloadNewStylePlugins(); }
};
}

PluginSelection::Outcome PluginSelection::prepare()
{
    const UnloadWhenDone unload{manager};
    Outcome outcome;
    const QStringList ticked = plugins.tickedPaths();
    updateCompatibility(true);
    for (const QString &path : ticked) {
        const PluginList::Row &row = plugins.at(plugins.find(path));
        if (!row.isTicked()) {
            outcome.refused << qMakePair(row.name, row.refusal);
        }
    }
    if (!outcome.refused.isEmpty()) {
        outcome.state = Outcome::Refused;
        return outcome;
    }
    if (ticked.isEmpty()) {
        return outcome;
    }

    isPrepared = prepareTicked(prepared, outcome.error);
    preparedPaths = tickedPaths();
    preparedValues = values;
    outcome.messages = prepared.messages;
    if (isPrepared) {
        outcome.state = outcome.messages.empty() ? Outcome::Ready : Outcome::Warned;
    } else {
        outcome.state = outcome.error.isEmpty() ? Outcome::NotReady : Outcome::Failed;
        outcome.isOnePluginsError = !prepared.errorPlugin.empty();
    }
    return outcome;
}

// With error empty when it fails, the plugins have said why in the result's messages
bool PluginSelection::prepareTicked(PluginManager::Preparation &result, QString &error)
{
    result = PluginManager::Preparation();
    error.clear();
    if (!settingsFolder) {
        settingsFolder.reset(new QTemporaryDir());
    }
    std::string folder;
    if (!settingsFolder->isValid() || !toAnsiPath(settingsFolder->path(), folder)) {
        error = tr("A folder for temporary files couldn't be made.");
        return false;
    }

    if (manager.prepare(tickedPaths(), readinessInput(), folder, result)) {
        return true;
    }
    if (!result.error.empty()) {
        error = result.errorPlugin.empty() ? coreMessageText(result.error)
            : tr("Plugin '%1': %2").arg(QString::fromUtf8(result.errorPlugin.c_str()), coreMessageText(result.error));
    } else if (result.messages.empty()) {
        error = tr("The plugins can't be used as things are.");
    }
    return false;
}

bool PluginSelection::modules(std::vector<MPQDRAFTPLUGINMODULE> &modules, QString &error)
{
    modules.clear();
    const std::vector<std::string> paths = tickedPaths();
    if (paths.empty()) {
        return true;
    }
    if (isPrepared && preparedPaths == paths && preparedValues == values) {
        modules = prepared.modules;
        return true;
    }

    const UnloadWhenDone unload{manager};
    PluginManager::Preparation now;
    if (!prepareTicked(now, error)) {
        if (error.isEmpty()) {
            error = tr("The plugins can't be used as things are.");
        }
        return false;
    }
    modules = now.modules;
    return true;
}
