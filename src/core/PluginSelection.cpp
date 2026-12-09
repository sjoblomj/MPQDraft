/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginSelection.cpp : PluginManager's rules of what can be used together:
// the order plugins load in, what they need and conflict with, the games they're
// for, MPQDraft's limits, whether they're ready, and the whole selection at once

#include "core/PluginManager.h"
#include "core/PluginManagerDetail.h"
#include "core/CodePageText.h"
#include "core/PluginSettings.h"
#include "core/System.h"
#include "core/GameData.h"
#include "core/GameDetection.h"
#include "core/PatcherLimits.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include "core/PluginLoader.h"
#include "core/TextEncoding.h"

using namespace PluginManagerDetail;

// What a plugin's CheckReady is given, with where its reports go. The context is
// the first member, so Report can find the rest.
struct ReadinessCall {
    MPQDRAFTREADINESS2 context;
    std::vector<PluginManager::ReadinessMessage> *messages;
    std::string pluginName;
};

// The call under way, so Report only accepts the context it belongs to. Each
// plugin's has its own address, so one a plugin kept from its own call isn't
// taken for the next plugin's.
static const ReadinessCall *activeReadinessCall = nullptr;

static void WINAPI reportReadiness(const MPQDRAFTREADINESS2 *lpContext, DWORD dwSeverity, LPCSTR lpszMessage) {
    if (!activeReadinessCall || lpContext != &activeReadinessCall->context || !lpszMessage) {
        return;
    }
    const std::string text = CutPluginMessage(lpszMessage);
    if (!IsValidUtf8(text)) {
        activeReadinessCall->messages->push_back({activeReadinessCall->pluginName, dwSeverity != MPQDRAFT_REPORT_WARNING,
            CoreMessage(CoreMessageCode::PluginMessageNotUtf8)});
        return;
    }
    activeReadinessCall->messages->push_back({activeReadinessCall->pluginName, dwSeverity != MPQDRAFT_REPORT_WARNING, CoreMessage::plain(text)});
}

bool PluginManager::checkReadiness(const ReadinessInput &input, std::vector<ReadinessMessage> &messages) {
    messages.clear();

    // What every plugin is told, in UTF-8. The strings mustn't move once pointed to.
    const std::string targetPath = ansiToUtf8(input.targetPath);
    const std::string gameVersion = getProgramVersion(input.targetPath);
    std::vector<std::string> mpqs;
    for (const std::string &mpq : input.mpqs) {
        mpqs.push_back(ansiToUtf8(mpq));
    }
    std::vector<LPCSTR> mpqPointers;
    for (const std::string &mpq : mpqs) {
        mpqPointers.push_back(mpq.c_str());
    }

    std::vector<PluginInfo *> plugins;
    std::vector<MPQDRAFTPLUGININFO2> pluginInfos;
    static const char *const empty = "";
    for (const std::string &path : input.plugins) {
        auto it = loadedPlugins.find(path);
        PluginInfo *info = it == loadedPlugins.end() ? nullptr : it->second.get();
        plugins.push_back(info);
        MPQDRAFTPLUGININFO2 pluginInfo = { empty, empty, empty };
        if (info) {
            pluginInfo.lpszID = info->description.id.c_str();
            pluginInfo.lpszName = info->strPluginName.c_str();
            pluginInfo.lpszVersion = info->description.version.c_str();
        }
        pluginInfos.push_back(pluginInfo);
    }

    // Kept until every plugin has been asked
    std::vector<ReadinessCall> calls(plugins.size());
    for (size_t i = 0; i < plugins.size(); i++) {
        PluginInfo *info = plugins[i];
        if (!info) {
            messages.push_back({ansiToUtf8(input.plugins[i]), true, CoreMessage(CoreMessageCode::PluginNotAdded)});
            continue;
        }
        if (!ensureLoaded(info)) {
            messages.push_back({info->strPluginName, true, info->loadError});
            continue;
        }

        // The plugin is only asked with settings it can use
        std::vector<std::pair<std::string, std::string>> settingValues;
        auto given = input.settings.find(input.plugins[i]);
        if (!resolveSettings(input.plugins[i], given == input.settings.end() ? SettingValues() : given->second, settingValues, messages)) {
            continue;
        }
        // A file the plugin writes is in the game's folder, unless it's a SEMPQ's, which is
        // for the players' folders. Its folder must be there, and players' computers may
        // not have one named.
        bool bOutputUsable = true;
        for (size_t iSetting = 0; iSetting < settingValues.size() && iSetting < info->description.settings.size(); iSetting++) {
            const PluginSetting &setting = info->description.settings[iSetting];
            std::string &value = settingValues[iSetting].second;
            if (setting.type != PluginSetting::Output || !OutputSettingHasFolder(value)) {
                value = setting.type == PluginSetting::Output && !input.forSEMPQ ? ResolveOutputSetting(value, targetPath) : value;
                continue;
            }
            if (input.forSEMPQ) {
                messages.push_back({info->strPluginName, false, CoreMessage(CoreMessageCode::SettingOutputFolderInSEMPQ, {setting.label, value})});
                continue;
            }
            value = ResolveOutputSetting(value, targetPath);
            const std::string folder = value.substr(0, value.find_last_of("\\/"));
            if (!folder.empty() && !folderExistsUtf8(folder)) {
                messages.push_back({info->strPluginName, true, CoreMessage(CoreMessageCode::SettingOutputFolderMissing, {setting.label, folder})});
                bOutputUsable = false;
            }
        }
        if (!bOutputUsable) {
            continue;
        }

        std::vector<MPQDRAFTSETTING2> settings;
        for (const auto &value : settingValues) {
            settings.push_back({value.first.c_str(), value.second.c_str()});
        }

        ReadinessCall &call = calls[i];
        memset(&call.context, 0, sizeof(call.context));
        call.context.cbSize = sizeof(call.context);
        call.context.dwFlags = (input.forSEMPQ ? MPQDRAFT_READY_SEMPQ : 0) | (input.noUI ? MPQDRAFT_READY_NO_UI : 0);
        call.context.lpszGame = input.game.c_str();
        call.context.lpszTargetPath = targetPath.c_str();
        call.context.lpszGameVersion = gameVersion.c_str();
        call.context.nMPQs = (DWORD)mpqPointers.size();
        call.context.lplpszMPQs = mpqPointers.empty() ? nullptr : mpqPointers.data();
        call.context.nPlugins = (DWORD)pluginInfos.size();
        call.context.cbPluginInfo = sizeof(MPQDRAFTPLUGININFO2);
        call.context.lpPlugins = pluginInfos.data();
        call.context.Report = reportReadiness;
        call.context.nSettings = (DWORD)settings.size();
        call.context.cbSetting = sizeof(MPQDRAFTSETTING2);
        call.context.lpSettings = settings.empty() ? nullptr : settings.data();
        call.messages = &messages;
        call.pluginName = info->strPluginName;

        activeReadinessCall = &call;
        info->pPlugin->CheckReady(&call.context);
        activeReadinessCall = nullptr;
    }

    for (const ReadinessMessage &message : messages) {
        if (message.error) {
            return false;
        }
    }
    return true;
}

void PluginManager::ReadinessInput::setProgram(const std::string &program) {
    targetPath = program;
    game = gameForProgram(program);
    possibleGames = game.empty() ? gamesForProgram(program) : std::vector<std::string>();
}

std::vector<std::string> PluginManager::ReadinessInput::gamesItMayBe() const {
    return game.empty() ? possibleGames : std::vector<std::string>{game};
}

PluginManager::Compatibility PluginManager::checkCompatibility(const std::string &path, const std::vector<std::string> &gamesItMayBe,
                                                               const std::string &program, bool loadIfNeeded) {
    Compatibility result;
    auto it = loadedPlugins.find(path);
    if (it == loadedPlugins.end()) {
        return result;
    }
    PluginInfo *info = it->second.get();

    // A plugin lists games by any of their names on the command line
    const std::vector<std::string> &games = info->description.games;
    if (!games.empty() && !gamesItMayBe.empty()) {
        const std::vector<SupportedGame> &supported = getSupportedGames();
        bool bListed = false;
        for (const std::string &game : gamesItMayBe) {
            const std::string wanted = toLowerAscii(game, CODE_PAGE_UTF8);
            const GameComponent *chosen = nullptr;
            for (const SupportedGame &candidate : supported) {
                for (const GameComponent &component : candidate.components) {
                    for (const std::string &alias : component.aliases) {
                        if (toLowerAscii(alias, CODE_PAGE_UTF8) == wanted) {
                            chosen = &component;
                        }
                    }
                }
            }

            for (const std::string &listed : games) {
                const std::string name = toLowerAscii(listed, CODE_PAGE_UTF8);
                bListed = bListed || name == wanted;
                if (chosen) {
                    for (const std::string &alias : chosen->aliases) {
                        bListed = bListed || toLowerAscii(alias, CODE_PAGE_UTF8) == name;
                    }
                }
            }
        }
        if (!bListed) {
            result.compatible = false;
            // Shown by the names the user knows them by, such as "Starcraft: Campaign Editor"
            for (const std::string &listed : games) {
                std::string shown = listed;
                for (const SupportedGame &candidate : supported) {
                    for (const GameComponent &component : candidate.components) {
                        for (const std::string &alias : component.aliases) {
                            if (toLowerAscii(alias, CODE_PAGE_UTF8) == toLowerAscii(listed, CODE_PAGE_UTF8)) {
                                shown = component.componentName.compare(0, candidate.gameName.size(), candidate.gameName) == 0
                                    ? component.componentName : candidate.gameName + ": " + component.componentName;
                            }
                        }
                    }
                }
                result.otherGames.push_back(shown);
            }
            return result;
        }
    }
    std::string reason;
    if (!program.empty() && (info->pPlugin || loadIfNeeded) && ensureLoaded(info)
        && !info->pPlugin->CanPatchExecutable(program, reason)) {
        result.compatible = false;
        result.refusesProgram = true;
        if (!reason.empty()) {
            result.refusal = IsValidUtf8(reason) ? CoreMessage::plain(reason) : CoreMessage(CoreMessageCode::PluginMessageNotUtf8);
        }
    }
    return result;
}

PluginManager::ValidationResult PluginManager::validateSelection(
        const std::vector<std::string> &selectedPaths, bool loadPlugins) {

    ValidationResult result;
    result.valid = true;
    result.selectedCount = 0;
    result.totalModules = 0;
    result.errorMessage.clear();

    // Which plugin has each component number and ID, to find two with the same
    std::map<uint32_t, const PluginInfo*> byNumber;
    std::map<std::string, const PluginInfo*> byID;

    // Count selected plugins and modules
    for (const std::string &path : selectedPaths) {
        auto it = loadedPlugins.find(path);
        if (it == loadedPlugins.end()) {
            continue;  // Plugin not loaded, skip
        }

        result.selectedCount++;

        // The limit is on the plugins' modules besides their DLLs, which MAX_MPQDRAFT_PLUGINS limits,
        // and besides the modules MPQDraft makes for their settings
        // Get the plugin info to count auxiliary modules. This loads a
        // new-style plugin, if it isn't already and loadPlugins is set.
        PluginInfo *info = it->second.get();
        if ((loadPlugins || info->pPlugin) && !ensureLoaded(info) && result.valid) {
            result.valid = false;
            result.errorMessage = info->loadError;
        }
        // An old-style plugin is only asked for its modules right before a patch, once it's
        // ready, as MPQDraftPlugin.h says, so prepare counts them then
        if ((loadPlugins || info->pPlugin) && info->pPlugin && info->pPlugin->IsNewStyle()) {
            result.totalModules += getAuxiliaryModuleCount(info);
        }

        auto sameID = info->description.id.empty() ? byID.end() : byID.find(info->description.id);
        if (sameID != byID.end() && result.valid) {
            result.valid = false;
            result.errorMessage = CoreMessage(CoreMessageCode::SamePluginTwice, {sameID->second->strPluginName, info->strPluginName});
        }
        if (!info->description.id.empty()) {
            byID[info->description.id] = info;
        }

        auto other = byNumber.find(info->dwPluginID);
        if (other != byNumber.end() && result.valid) {
            result.valid = false;
            result.errorMessage = CoreMessage(CoreMessageCode::SamePluginNumber, {other->second->strPluginName, info->strPluginName});
        }
        byNumber[info->dwPluginID] = info;
    }

    // What the plugins say of each other
    std::vector<std::string> ordered;
    CoreMessage orderError;
    if (result.valid && !orderSelection(selectedPaths, ordered, orderError)) {
        result.valid = false;
        result.errorMessage = orderError;
    }

    // Check limits
    if (!result.valid) {
        // Two plugins with the same number, as set above
    } else if (result.selectedCount > MAX_MPQDRAFT_PLUGINS) {
        result.valid = false;
        result.errorMessage = CoreMessage(CoreMessageCode::TooManyPlugins, {std::to_string(MAX_MPQDRAFT_PLUGINS)});
    } else if (result.totalModules > MAX_AUXILIARY_MODULES) {
        result.valid = false;
        result.errorMessage = CoreMessage(CoreMessageCode::TooManyPluginFiles, {std::to_string(MAX_AUXILIARY_MODULES)});
    }

    return result;
}

// How a new-style plugin's description names an old-style plugin: by the
// number it gives in Identify, as "0x" and eight hexadecimal digits
static std::string oldStylePluginID(uint32_t dwPluginID) {
    char szID[16];
    snprintf(szID, sizeof(szID), "0x%08x", (unsigned)dwPluginID);
    return szID;
}

bool PluginManager::orderSelection(const std::vector<std::string> &selectedPaths, std::vector<std::string> &ordered,
                                   CoreMessage &error) const {
    // Old-style plugins have no description, and say nothing of other plugins,
    // but new-style plugins can name them, by their numbers
    std::vector<std::string> paths;
    std::vector<PluginDescription> oldStyle;
    oldStyle.reserve(selectedPaths.size());  // They're pointed to, so they mustn't move
    std::vector<const PluginDescription*> descriptions;
    for (const std::string &path : selectedPaths) {
        auto it = loadedPlugins.find(path);
        if (it == loadedPlugins.end()) {
            continue;
        }
        paths.push_back(path);
        if (it->second->description.id.empty()) {
            PluginDescription description;
            description.id = oldStylePluginID(it->second->dwPluginID);
            description.name = it->second->strPluginName;
            oldStyle.push_back(description);
            descriptions.push_back(&oldStyle.back());
        } else {
            descriptions.push_back(&it->second->description);
        }
    }

    // A plugin in the list that isn't selected can be named in an error
    std::map<std::string, std::string> knownNames;
    for (const auto &entry : loadedPlugins) {
        const PluginInfo *info = entry.second.get();
        knownNames[info->description.id.empty() ? oldStylePluginID(info->dwPluginID) : info->description.id] = info->strPluginName;
    }

    std::vector<size_t> order;
    const bool possible = OrderPlugins(descriptions, order, error, knownNames);
    ordered.clear();
    for (size_t place : order) {
        ordered.push_back(paths[place]);
    }
    return possible;
}

bool PluginManager::prepare(const std::vector<std::string> &selection, ReadinessInput input, const std::string &tempDir,
                            Preparation &prepared) {
    prepared = Preparation();

    // A plugin is loaded after those it says it needs or comes after. Otherwise the order given is kept.
    if (!orderSelection(selection, prepared.ordered, prepared.error)) {
        return false;
    }

    // Plugins for other games, or that refuse the program, can't be used. A SEMPQ's players may
    // have another version of the game, so only the games are checked then.
    const std::string program = input.forSEMPQ ? std::string() : input.targetPath;
    for (const std::string &path : prepared.ordered) {
        const Compatibility compatibility = checkCompatibility(path, input.gamesItMayBe(), program, true);
        if (!compatibility.compatible) {
            prepared.incompatible.push_back(std::make_pair(path, compatibility));
        }
    }
    if (!prepared.incompatible.empty()) {
        return false;
    }

    // With the plugins loaded, their own files are counted too
    const ValidationResult validation = validateSelection(prepared.ordered);
    if (!validation.valid) {
        prepared.error = validation.errorMessage;
        return false;
    }

    // Asked all at once, so every problem is shown
    input.plugins = prepared.ordered;
    if (!checkReadiness(input, prepared.messages)) {
        return false;
    }

    // Each plugin's own modules, and those that carry its settings
    std::vector<MPQDRAFTPLUGINMODULE> modules;
    for (const std::string &path : prepared.ordered) {
        std::vector<MPQDRAFTPLUGINMODULE> pluginModules;
        const auto given = input.settings.find(path);
        if (!getPluginModules(path, pluginModules, prepared.error)
            || !getSettingModules(path, given == input.settings.end() ? SettingValues() : given->second, tempDir, pluginModules, prepared.error)) {
            const PluginInfo *info = getPluginInfo(path);
            prepared.errorPlugin = info ? info->strPluginName : utf8Path(path);
            return false;
        }
        modules.insert(modules.end(), pluginModules.begin(), pluginModules.end());
    }

    // The plugins' own files, besides their DLLs and the files of their settings, which
    // validateSelection could only count for new-style plugins
    size_t nAuxiliary = 0;
    for (const MPQDRAFTPLUGINMODULE &module : modules) {
        if (module.dwModuleID != 0 && module.dwModuleID < MPQDRAFT_FIRST_RESERVED_MODULE_ID) {
            nAuxiliary++;
        }
    }
    if (nAuxiliary > MAX_AUXILIARY_MODULES) {
        prepared.error = CoreMessage(CoreMessageCode::TooManyPluginFiles, {std::to_string(MAX_AUXILIARY_MODULES)});
        return false;
    }
    prepared.modules = modules;
    return true;
}

// Whether two file names are the same but for the case of ASCII letters, as Windows takes them
static bool sameFileName(const std::string &first, const std::string &second) {
    if (first.size() != second.size()) {
        return false;
    }
    for (size_t i = 0; i < first.size(); i++) {
        const unsigned char a = (unsigned char)first[i], b = (unsigned char)second[i];
        if ((a >= 'A' && a <= 'Z' ? a + 32 : a) != (b >= 'A' && b <= 'Z' ? b + 32 : b)) {
            return false;
        }
    }
    return true;
}

void PluginManager::ReadinessInput::setTarget(const PatchTarget &target) {
    if (!target.useRegistry) {
        // The game beside a launcher, unless it isn't there, as the launcher and stub do
        const std::string patched = targetProgramPath(target);
        setProgram(target.targetFileName.empty() || fileExists(patched) ? patched : target.programPath);
        return;
    }

    // A supported game's, which is found here as the stub finds it on the player's computer
    if (!target.valueIsFullPath) {
        for (const SupportedGame &supported : getSupportedGames()) {
            if (supported.registryKey != target.registryKey || supported.registryValue != target.registryValue) {
                continue;
            }
            for (const GameComponent &component : supported.components) {
                if (!component.aliases.empty() && sameFileName(component.fileName, target.spawnFileName)
                    && sameFileName(component.targetFileName, target.targetFileName)) {
                    game = component.aliases[0];
                    possibleGames.clear();
                    if (!utf8ToAnsi(locateComponent(supported.registryKey, supported.registryValue, component.targetFileName), targetPath)) {
                        targetPath.clear();
                    }
                    return;
                }
            }
        }
    }

    // Only its file name, as the folder the registry has is the player's
    setProgram(target.valueIsFullPath ? std::string() : target.targetFileName);
    targetPath.clear();
}
