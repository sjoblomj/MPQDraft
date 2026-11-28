/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginManager.cpp : Implementation of frontend-free plugin management

#include "core/PluginManager.h"
#include "core/ProgramVersion.h"
#include "core/PluginSettings.h"
#include "core/GameData.h"
#include <fstream>
#include "core/PatcherLimits.h"  // For MAX_MPQDRAFT_PLUGINS, MAX_AUXILIARY_MODULES
#include <cstring>
#include <cctype>
#ifdef _WIN32
#include "core/TextEncoding.h"
#endif

// A path in the system code page, in UTF-8, for a message
static std::string utf8Path(const std::string &path) {
#ifdef _WIN32
    return ansiToUtf8(path);
#else
    return path;
#endif
}

// Whether two file names are the same, whatever the case of their letters
static bool isSameFileName(const char *first, const char *second) {
    for (; *first && *second; first++, second++) {
        if (tolower((unsigned char)*first) != tolower((unsigned char)*second)) {
            return false;
        }
    }
    return *first == *second;
}

// Makes sure a plugin's modules, with the plugin's own file first as module 0,
// can be told apart. A module is found by its ID, in the game and when a SEMPQ
// unpacks it, so of two with the same ID the second would be taken for the
// first, and one with ID 0 for the plugin's own file. The same file given
// twice is kept once, as it can't be taken for another. Returns why they can't
// be told apart, or an empty text if they can.
static CoreMessage removeRepeatedModules(std::vector<MPQDRAFTPLUGINMODULE> &modules) {
    for (size_t i = 1; i < modules.size(); i++) {
        for (size_t earlier = 0; earlier < i; earlier++) {
            if (modules[earlier].dwModuleID != modules[i].dwModuleID) {
                continue;
            }
            if (!isSameFileName(modules[earlier].szModuleFileName, modules[i].szModuleFileName)) {
                return modules[i].dwModuleID == 0 ? CoreMessage(CoreMessageCode::PluginFileNumberedZero)
                    : CoreMessage(CoreMessageCode::PluginFilesSameNumber, {std::to_string(modules[i].dwModuleID)});
            }
            modules.erase(modules.begin() + i);
            i--;
            break;
        }
    }
    return CoreMessage();
}

#ifdef _WIN32
#include <windows.h>
#include <shlwapi.h>
#include "core/PluginLoader.h"
#include "core/TextEncoding.h"

static bool LoadPluginCode(PluginInfo &pluginInfo, std::string &error);

// Helper function to load a plugin and retrieve its information
bool PluginManager::LoadPluginInfo(const char* fileName, PluginInfo &pluginInfo, std::string &error) {
    // A new-style plugin's description is read first, without running any of its
    // code, so a plugin MPQDraft can't use is refused before it runs
    bool hasDescription = false;
    std::string descriptionText;
    if (!ReadPluginDescriptionText(fileName, hasDescription, descriptionText)) {
        return false;
    }
    if (hasDescription && !ParsePluginDescription(descriptionText, GetMPQDraftVersion(), pluginInfo.description, error)) {
        return false;
    }
    pluginInfo.strFileName = fileName;

    // A new-style plugin's description says all MPQDraft needs to list it, so its
    // code is only loaded once it's used. See ensureLoaded.
    // It's shown in the language MPQDraft is, where the plugin has it in that.
    if (hasDescription) {
        pluginInfo.description = LocalizePluginDescription(pluginInfo.description, GetPluginLanguage(MPQDRAFT_HOST_SETUP));
        pluginInfo.strPluginName = pluginInfo.description.name;
        return true;
    }

    // An old-style plugin has to be loaded to learn its name
    return LoadPluginCode(pluginInfo, error);
}

// Loads the plugin's DLL, which runs its code
static bool LoadPluginCode(PluginInfo &pluginInfo, std::string &error) {
	const bool hasDescription = !pluginInfo.description.id.empty();

	// The DLLs the plugin imports are looked for beside it first, as it may ship some of its own
	pluginInfo.hDLLModule = LoadLibraryExA(pluginInfo.strFileName.c_str(), NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
	if (!pluginInfo.hDLLModule)
		return false;

	// Get the plugin, of either style
	pluginInfo.pPlugin = LoadPlugin(pluginInfo.hDLLModule, MPQDRAFT_HOST_SETUP, nullptr, nullptr);
	if (pluginInfo.pPlugin && pluginInfo.pPlugin->IsNewStyle() != hasDescription) {
		error = hasDescription
			? "The plugin has a description, which only new-style plugins have, but doesn't export GetMPQDraftPlugin2."
			: "The plugin is a new-style plugin, but has no description.";
		delete pluginInfo.pPlugin;
		pluginInfo.pPlugin = nullptr;
	}
	if (!pluginInfo.pPlugin) {
		FreeLibrary(pluginInfo.hDLLModule);
		pluginInfo.hDLLModule = nullptr;
		return false;
	}

	// A new-style plugin's name and number are already known
	if (hasDescription) {
		pluginInfo.pPlugin->SetName(pluginInfo.strPluginName);
		pluginInfo.pPlugin->SetID(pluginInfo.dwPluginID);
	}
	pluginInfo.dwPluginID = pluginInfo.pPlugin->GetID();
	pluginInfo.strPluginName = pluginInfo.pPlugin->GetName();
	return true;
}

// Loads a new-style plugin's code the first time it's needed. Returns false if
// it can't be, now or before, with the reason in loadError.
static bool ensureLoaded(PluginInfo *info) {
	if (!info) {
		return false;
	}
	if (info->pPlugin) {
		return true;
	}
	if (info->bLoadFailed) {
		return false;
	}

	std::string error;
	if (LoadPluginCode(*info, error)) {
		return true;
	}
	info->bLoadFailed = true;
	info->loadError = CoreMessage(CoreMessageCode::PluginNotLoaded, {info->strPluginName},
		{error.empty() ? CoreMessage(CoreMessageCode::PluginNotLoadedReason) : CoreMessage::plain(error)});
	return false;
}

bool PluginManager::configurePlugin(const std::string &path, void *hwnd) {
    auto it = loadedPlugins.find(path);
	if (it == loadedPlugins.end()) {
		return false;
	}

	// New-style plugins have nothing to configure this way, so aren't loaded for it
	PluginInfo *info = it->second;
	if (info && !info->description.id.empty()) {
		return true;
	}
	if (!ensureLoaded(info)) {
		return false;
	}

	return info->pPlugin->Configure((HWND)hwnd);
}

// What a plugin's CheckReady is given, with where its reports go. The context is
// the first member, so Report can find the rest.
struct ReadinessCall {
    MPQDRAFTREADINESS2 context;
    std::vector<PluginManager::ReadinessMessage> *messages;
    std::string pluginName;
};

// The call under way, so Report only accepts the context it belongs to
static const ReadinessCall *activeReadinessCall = nullptr;

// The longest message a plugin may report, in bytes; longer ones are cut off
static const size_t MAX_READINESS_MESSAGE = 4096;

static void WINAPI reportReadiness(const MPQDRAFTREADINESS2 *lpContext, DWORD dwSeverity, LPCSTR lpszMessage) {
    if (!activeReadinessCall || lpContext != &activeReadinessCall->context || !lpszMessage) {
        return;
    }
    size_t length = 0;
    while (length < MAX_READINESS_MESSAGE && lpszMessage[length]) {
        length++;
    }
    // Cut off before a letter that doesn't fit, rather than in the middle of it. The bytes
    // that go on with a letter are 10xxxxxx, and a letter has at most three of them.
    for (int i = 0; i < 3 && length > 0 && ((unsigned char)lpszMessage[length] & 0xC0) == 0x80; i++) {
        length--;
    }
    std::string text(lpszMessage, length);
    if (!IsValidUtf8(text)) {
        activeReadinessCall->messages->push_back({activeReadinessCall->pluginName, dwSeverity != MPQDRAFT_REPORT_WARNING,
            CoreMessage(CoreMessageCode::PluginMessageNotUtf8)});
        return;
    }
    activeReadinessCall->messages->push_back({activeReadinessCall->pluginName, dwSeverity != MPQDRAFT_REPORT_WARNING, CoreMessage::plain(text)});
}

bool PluginManager::checkReadiness(const ReadinessInput &input, std::vector<ReadinessMessage> &messages) const {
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
        PluginInfo *info = it == loadedPlugins.end() ? nullptr : it->second;
        plugins.push_back(info);
        MPQDRAFTPLUGININFO2 pluginInfo = { empty, empty, empty };
        if (info) {
            pluginInfo.lpszID = info->description.id.c_str();
            pluginInfo.lpszName = info->strPluginName.c_str();
            pluginInfo.lpszVersion = info->description.version.c_str();
        }
        pluginInfos.push_back(pluginInfo);
    }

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
        std::vector<MPQDRAFTSETTING2> settings;
        for (const auto &value : settingValues) {
            settings.push_back({value.first.c_str(), value.second.c_str()});
        }

        ReadinessCall call;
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

// Helper function to get the number of auxiliary modules for a plugin
static int getAuxiliaryModuleCount(PluginInfo *info) {
    if (ensureLoaded(info)) {
		return static_cast<int>(info->pPlugin->CountModules());
	}
    return 0;
}

// Helper function to get auxiliary modules for a plugin
// Appends the modules to the provided vector. A plugin that gives inconsistent
// counts is treated as failing.
static bool getAuxiliaryModules(PluginInfo *info, std::vector<MPQDRAFTPLUGINMODULE> &modules) {
    if (!ensureLoaded(info)) {
        return false;
    }
    return info->pPlugin->GetModules(modules);
}

void freePluginInfo(PluginInfo *info) {
    delete info->pPlugin;
    if (info->hDLLModule) {
		FreeLibrary(info->hDLLModule);
    }
    delete info;
}

#else // Non-Windows stubs for plugin loading functions

// Helper function to load a plugin and retrieve its information
bool PluginManager::LoadPluginInfo(const char* fileName, PluginInfo &pluginInfo, std::string &error) {

    // Plugin loading is not supported on non-Windows platforms,
    // since plugins are Windows DLLs.
    (void)fileName;
    (void)pluginInfo;
    (void)error;
    return false;
}

// Plugins can't be loaded on other platforms than Windows
static bool ensureLoaded(PluginInfo *info) {
    (void)info;
    return false;
}

bool PluginManager::configurePlugin(const std::string &path, void *hwnd) {
    // Plugin configuration is not available on non-Windows platforms
    (void)path;
    (void)hwnd;
    return false;
}

bool PluginManager::checkReadiness(const ReadinessInput &input, std::vector<ReadinessMessage> &messages) const {
    (void)input;
    messages.clear();
    return false;
}

// Helper function to get the number of auxiliary modules for a plugin
// Returns 0 on non-Windows
static int getAuxiliaryModuleCount(PluginInfo *info) {
    (void)info;  // Suppress unused parameter warning
    return 0;
}

// Helper function to get auxiliary modules for a plugin
// Returns true on non-Windows (no modules to get)
static bool getAuxiliaryModules(PluginInfo *info, std::vector<MPQDRAFTPLUGINMODULE> &modules) {
    (void)info;
    (void)modules;
    return true;  // No modules on non-Windows
}

// The DLL can only be unloaded on Windows.
void freePluginInfo(PluginInfo *info) {
    delete info;
}
#endif


// Lower-case, for comparing extensions
static std::string toLowerAscii(std::string text) {
    for (char &c : text) {
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
    }
    return text;
}

// Checks a file setting's value, which isn't empty. Returns an empty string if
// it's fine, or else what's wrong.
static CoreMessage checkSettingFile(const PluginSetting &setting, const std::string &value) {
    const std::string &where = setting.label;
#ifdef _WIN32
    const std::wstring wide = utf8ToWide(value);
    if (PathIsRelativeW(wide.c_str())) {
        return CoreMessage(CoreMessageCode::SettingFileNotFullPath, {where, value});
    }
    const DWORD dwAttributes = GetFileAttributesW(wide.c_str());
    if (dwAttributes == INVALID_FILE_ATTRIBUTES || (dwAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        return CoreMessage(CoreMessageCode::SettingFileMissing, {where, value});
    }
    // The games can only open files named in the system code page
    std::string ansi;
    if (!utf8ToAnsi(value, ansi)) {
        return CoreMessage(CoreMessageCode::SettingFileNameUnusable, {where, value});
    }
#endif
    if (setting.extensions.empty()) {
        return CoreMessage();
    }
    const size_t dot = value.find_last_of('.');
    const size_t slash = value.find_last_of("\\/");
    const std::string extension = dot == std::string::npos || (slash != std::string::npos && dot < slash)
        ? std::string() : toLowerAscii(value.substr(dot + 1));
    std::string allowed;
    for (const std::string &candidate : setting.extensions) {
        if (toLowerAscii(candidate) == extension) {
            return CoreMessage();
        }
        allowed += (allowed.empty() ? "" : ", ") + ("." + candidate);
    }
    return CoreMessage(CoreMessageCode::SettingFileWrongType, {where, allowed});
}

// A module of the plugin, or false if its path is too long for one
static bool makeModule(uint32_t dwPluginID, uint32_t dwModuleID, const std::string &ansiPath, MPQDRAFTPLUGINMODULE &module) {
    if (ansiPath.length() >= MPQDRAFT_MAX_PATH) {
        return false;
    }
    memset(&module, 0, sizeof(module));
    module.dwComponentID = dwPluginID;
    module.dwModuleID = dwModuleID;
    module.bExecute = 0;
    strcpy(module.szModuleFileName, ansiPath.c_str());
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
                                                               const std::string &program, bool loadIfNeeded) const {
    Compatibility result;
    auto it = loadedPlugins.find(path);
    if (it == loadedPlugins.end()) {
        return result;
    }
    PluginInfo *info = it->second;

    // A plugin lists games by any of their names on the command line
    const std::vector<std::string> &games = info->description.games;
    if (!games.empty() && !gamesItMayBe.empty()) {
        const std::vector<SupportedGame> supported = getSupportedGames();
        bool bListed = false;
        for (const std::string &game : gamesItMayBe) {
            const std::string wanted = toLowerAscii(game);
            const GameComponent *chosen = nullptr;
            for (const SupportedGame &candidate : supported) {
                for (const GameComponent &component : candidate.components) {
                    for (const std::string &alias : component.aliases) {
                        if (toLowerAscii(alias) == wanted) {
                            chosen = &component;
                        }
                    }
                }
            }

            for (const std::string &listed : games) {
                const std::string name = toLowerAscii(listed);
                bListed = bListed || name == wanted;
                if (chosen) {
                    for (const std::string &alias : chosen->aliases) {
                        bListed = bListed || toLowerAscii(alias) == name;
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
                            if (toLowerAscii(alias) == toLowerAscii(listed)) {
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
#ifdef _WIN32
    if (!program.empty() && (info->pPlugin || loadIfNeeded) && ensureLoaded(info)
        && !info->pPlugin->CanPatchExecutable(program)) {
        result.compatible = false;
        result.refusesProgram = true;
    }
#else
    (void)program;
    (void)loadIfNeeded;
#endif
    return result;
}

bool PluginManager::getPluginModules(const std::string &path, std::vector<MPQDRAFTPLUGINMODULE> &modules, CoreMessage &error) const {
    error.clear();
    auto it = loadedPlugins.find(path);
    if (it == loadedPlugins.end()) {
        error = CoreMessage(CoreMessageCode::PluginNotAdded);
        return false;
    }
#ifdef _WIN32
    PluginInfo *info = it->second;
    if (!ensureLoaded(info)) {
        error = info->loadError;
        return false;
    }

    // First the plugin's own file, as module 0, which is the one run
    std::vector<MPQDRAFTPLUGINMODULE> found(1);
    memset(&found[0], 0, sizeof(found[0]));
    found[0].dwComponentID = info->dwPluginID;
    found[0].dwModuleID = 0;
    found[0].bExecute = 1;
    strncpy(found[0].szModuleFileName, info->strFileName.c_str(), MPQDRAFT_MAX_PATH - 1);

    if (!getAuxiliaryModules(info, found)) {
        error = CoreMessage(CoreMessageCode::PluginFilesFailed);
        const std::string message = info->pPlugin->GetErrorMessage();
        if (!message.empty()) {
            error.details.push_back(CoreMessage::plain(message));
        }
        return false;
    }
    const CoreMessage repeated = removeRepeatedModules(found);
    if (!repeated.empty()) {
        error = CoreMessage(CoreMessageCode::PluginFilesNotDistinct, {}, {repeated});
        return false;
    }
    modules.insert(modules.end(), found.begin(), found.end());
    return true;
#else
    (void)modules;
    error = CoreMessage(CoreMessageCode::PluginsOnlyOnWindows);
    return false;
#endif
}

bool PluginManager::getSettingModules(const std::string &path, const SettingValues &given, const std::string &tempDir,
                                      std::vector<MPQDRAFTPLUGINMODULE> &modules, CoreMessage &error) const {
    error.clear();
    std::vector<std::pair<std::string, std::string>> values;
    std::vector<ReadinessMessage> messages;
    if (!resolveSettings(path, given, values, messages)) {
        // The first, which is what has to be put right first
        if (!messages.empty()) {
            error = messages.front().text;
        }
        return false;
    }
    const PluginInfo *info = loadedPlugins.find(path)->second;
    const std::vector<PluginSetting> &settings = info->description.settings;
    if (settings.empty()) {
        return true;
    }

    std::vector<MPQDRAFTPLUGINMODULE> settingModules;
    std::vector<std::pair<std::string, std::string>> otherValues;
    for (size_t i = 0; i < settings.size(); i++) {
        if (settings[i].type != PluginSetting::File) {
            otherValues.push_back(values[i]);
            continue;
        }
        if (values[i].second.empty()) {
            continue;
        }
        std::string ansiPath = values[i].second;
#ifdef _WIN32
        utf8ToAnsi(values[i].second, ansiPath);  // resolveSettings has checked that it can be
#endif
        MPQDRAFTPLUGINMODULE module;
        if (!makeModule(info->dwPluginID, settingFileModuleID((uint32_t)i), ansiPath, module)) {
            error = CoreMessage(CoreMessageCode::SettingFilePathTooLong, {settings[i].label});
            return false;
        }
        settingModules.push_back(module);
    }

    char szName[32];
    snprintf(szName, sizeof(szName), "settings-%08X.txt", (unsigned)info->dwPluginID);
    const std::string valuesPath = tempDir + (tempDir.empty() || tempDir.back() == '\\' ? "" : "\\") + szName;
    MPQDRAFTPLUGINMODULE valuesModule;
    if (!makeModule(info->dwPluginID, SETTINGS_VALUES_MODULE_ID, valuesPath, valuesModule)) {
        error = CoreMessage(CoreMessageCode::TempFolderPathTooLong);
        return false;
    }
    std::ofstream file(valuesPath.c_str(), std::ios::binary | std::ios::trunc);
    const std::string text = FormatSettingValues(otherValues);
    file.write(text.data(), (std::streamsize)text.size());
    file.close();
    if (!file) {
        error = CoreMessage(CoreMessageCode::SettingsNotWritten, {utf8Path(valuesPath)});
        return false;
    }

    modules.push_back(valuesModule);
    modules.insert(modules.end(), settingModules.begin(), settingModules.end());
    return true;
}

// A path made full, relative to the current folder, in UTF-8
static std::string fullPathUtf8(const std::string &path) {
#ifdef _WIN32
    const std::wstring wide = utf8ToWide(path);
    const DWORD nLength = GetFullPathNameW(wide.c_str(), 0, nullptr, nullptr);
    if (nLength == 0) {
        return path;
    }
    std::wstring full(nLength, L'\0');
    const DWORD nWritten = GetFullPathNameW(wide.c_str(), nLength, &full[0], nullptr);
    if (nWritten == 0 || nWritten >= nLength) {
        return path;
    }
    full.resize(nWritten);
    const int nBytes = WideCharToMultiByte(CP_UTF8, 0, full.c_str(), (int)full.size(), nullptr, 0, nullptr, nullptr);
    std::string utf8(nBytes, '\0');
    WideCharToMultiByte(CP_UTF8, 0, full.c_str(), (int)full.size(), &utf8[0], nBytes, nullptr, nullptr);
    return utf8;
#else
    return path;
#endif
}

bool PluginManager::assignSettingOptions(const std::vector<std::string> &plugins, const std::vector<std::string> &options,
                                         std::map<std::string, SettingValues> &settings, CoreMessage &error) const {
    error.clear();
    for (const std::string &option : options) {
        const size_t equals = option.find('=');
        if (equals == std::string::npos) {
            error = CoreMessage(CoreMessageCode::OptionWithoutEquals, {option});
            return false;
        }
        const std::string left = option.substr(0, equals);
        const size_t colon = left.find(':');
        const std::string id = colon == std::string::npos ? std::string() : left.substr(0, colon);
        const std::string name = colon == std::string::npos ? left : left.substr(colon + 1);

        // The selected plugins this could be for
        std::vector<std::pair<const std::string *, const PluginSetting *>> candidates;
        bool bIDFound = false;
        for (const std::string &path : plugins) {
            auto it = loadedPlugins.find(path);
            if (it == loadedPlugins.end()) {
                continue;
            }
            const PluginDescription &description = it->second->description;
            if (!id.empty() && description.id != id) {
                continue;
            }
            bIDFound = true;
            for (const PluginSetting &setting : description.settings) {
                if (setting.name == name) {
                    candidates.push_back({&path, &setting});
                }
            }
        }

        if (!id.empty() && !bIDFound) {
            error = CoreMessage(CoreMessageCode::OptionUnknownPlugin, {id, option});
            return false;
        }
        if (candidates.empty()) {
            error = CoreMessage(CoreMessageCode::OptionUnknownSetting, {name, option});
            return false;
        }
        if (candidates.size() > 1) {
            std::string examples;
            for (size_t i = 0; i < candidates.size(); i++) {
                examples += (i == 0 ? "" : ", ") + loadedPlugins.find(*candidates[i].first)->second->description.id + ":" + name + "=...";
            }
            error = CoreMessage(CoreMessageCode::OptionAmbiguousSetting, {name, examples});
            return false;
        }

        const std::string &path = *candidates[0].first;
        const PluginSetting &setting = *candidates[0].second;
        std::string value = option.substr(equals + 1);
        if (setting.type == PluginSetting::File && !value.empty()) {
            value = fullPathUtf8(value);
        }
        if (!settings[path].insert({name, value}).second) {
            error = CoreMessage(CoreMessageCode::SettingGivenTwice, {name});
            return false;
        }
    }
    return true;
}

bool PluginManager::resolveSettings(const std::string &path, const SettingValues &given,
                                    std::vector<std::pair<std::string, std::string>> &values,
                                    std::vector<ReadinessMessage> &messages) const {
    values.clear();
    auto it = loadedPlugins.find(path);
    if (it == loadedPlugins.end()) {
#ifdef _WIN32
        messages.push_back({ansiToUtf8(path), true, CoreMessage(CoreMessageCode::PluginNotAdded)});
#else
        messages.push_back({path, true, CoreMessage(CoreMessageCode::PluginNotAdded)});
#endif
        return false;
    }
    const PluginInfo *info = it->second;
    const std::vector<PluginSetting> &settings = info->description.settings;
    bool bValid = true;
    auto fail = [&](const CoreMessage &text) {
        messages.push_back({info->strPluginName, true, text});
        bValid = false;
    };

    for (const auto &entry : given) {
        bool bKnown = false;
        for (const PluginSetting &setting : settings) {
            bKnown = bKnown || setting.name == entry.first;
        }
        if (!bKnown) {
            fail(CoreMessage(CoreMessageCode::NoSuchSetting, {entry.first}));
        }
    }

    for (const PluginSetting &setting : settings) {
        auto value = given.find(setting.name);
        std::string text = value == given.end() ? setting.defaultValue : value->second;

        switch (setting.type) {
        case PluginSetting::Bool:
            if (text == "yes" || text == "1") {
                text = "1";
            } else if (text == "no" || text == "0") {
                text = "0";
            } else {
                fail(CoreMessage(CoreMessageCode::SettingNotYesOrNo, {setting.label, text}));
            }
            break;
        case PluginSetting::Choice:
            if (!text.empty()) {
                bool bFound = false;
                std::string choices;
                for (const PluginSettingChoice &choice : setting.choices) {
                    bFound = bFound || choice.value == text;
                    choices += (choices.empty() ? "" : ", ") + choice.value;
                }
                if (!bFound) {
                    fail(CoreMessage(CoreMessageCode::SettingNotAChoice, {setting.label, choices, text}));
                }
            }
            break;
        case PluginSetting::Text:
            if (text.find_first_of("\r\n") != std::string::npos) {
                fail(CoreMessage(CoreMessageCode::SettingNotOneLine, {setting.label}));
            } else if (!IsValidUtf8(text)) {
                fail(CoreMessage(CoreMessageCode::SettingNotUtf8, {setting.label}));
            }
            break;
        case PluginSetting::File:
            if (!text.empty()) {
                const CoreMessage problem = checkSettingFile(setting, text);
                if (!problem.empty()) {
                    fail(problem);
                }
            }
            break;
        }

        if (setting.required && text.empty()) {
            fail(CoreMessage(CoreMessageCode::SettingNeedsValue, {setting.label}));
        }
        values.push_back({setting.name, text});
    }
    return bValid;
}

// The language last given to setLanguage
static std::string chosenLanguage;

bool PluginManager::setLanguage(const std::string &language) {
#ifdef _WIN32
    if (!SetPluginLanguage(language.c_str())) {
        return false;
    }
#endif
    chosenLanguage = language;
    return true;
}

std::string PluginManager::getLanguage() {
    return chosenLanguage;
}

bool PluginManager::addPlugin(const std::string &path, CoreMessage &errorMessage) {
    // Don't add duplicates - silently filter them out
    if (loadedPlugins.find(path) != loadedPlugins.end() ||
        failedPlugins.find(path) != failedPlugins.end()) {
        return true;  // Already handled
    }

    // Try to load the plugin
    PluginInfo *info = new PluginInfo();
    std::string reason;
    bool loadSuccess = LoadPluginInfo(path.c_str(), *info, reason);

    if (!loadSuccess) {
        delete info;
        failedPlugins.insert(path);
        errorMessage = CoreMessage(CoreMessageCode::FailedToLoadPlugin, {utf8Path(path)},
            {reason.empty() ? CoreMessage(CoreMessageCode::PluginNotLoadedReason) : CoreMessage::plain(reason)});
        return false;
    }

    // New-style plugins don't choose a number, so each gets its own. It's given
    // to the plugin once it's loaded.
    if (!info->description.id.empty()) {
        if (nextComponentNumber == MPQDRAFT_COMPONENT) {
            nextComponentNumber++;
        }
        info->dwPluginID = nextComponentNumber++;
    }

    // Add to our map
    loadedPlugins[path] = info;
    return true;
}

bool PluginManager::removePlugin(const std::string &path) {
    // Remove from loaded plugins map and clean up
    auto it = loadedPlugins.find(path);
    if (it != loadedPlugins.end()) {
        PluginInfo *info = it->second;
        freePluginInfo(info);
        loadedPlugins.erase(it);
        return true;
    }

    // Remove from failed plugins set if it's there
    auto failedIt = failedPlugins.find(path);
    if (failedIt != failedPlugins.end()) {
        failedPlugins.erase(failedIt);
        return true;
    }

    return false;
}

void PluginManager::clear() {
    // Clean up all loaded plugins
    for (auto &pair : loadedPlugins) {
        PluginInfo *info = pair.second;
        freePluginInfo(info);
    }
    loadedPlugins.clear();
    failedPlugins.clear();
}

std::vector<std::string> PluginManager::getLoadedPlugins() const {
    std::vector<std::string> result;
    result.reserve(loadedPlugins.size());
    for (const auto &pair : loadedPlugins) {
        result.push_back(pair.first);
    }
    return result;
}

std::vector<std::string> PluginManager::getFailedPlugins() const {
    std::vector<std::string> result;
    result.reserve(failedPlugins.size());
    for (const std::string &path : failedPlugins) {
        result.push_back(path);
    }
    return result;
}

const PluginInfo* PluginManager::getPluginInfo(const std::string &path) const {
    auto it = loadedPlugins.find(path);
    if (it != loadedPlugins.end()) {
        return it->second;
    }
    return nullptr;
}

bool PluginManager::isPluginLoaded(const std::string &path) const {
    return loadedPlugins.find(path) != loadedPlugins.end();
}

bool PluginManager::isPluginFailed(const std::string &path) const {
    return failedPlugins.find(path) != failedPlugins.end();
}

PluginManager::ValidationResult PluginManager::validateSelection(
        const std::vector<std::string> &selectedPaths, bool loadPlugins) const {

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
        PluginInfo *info = it->second;
        if ((loadPlugins || info->pPlugin) && !ensureLoaded(info) && result.valid) {
            result.valid = false;
            result.errorMessage = info->loadError;
        }
        if (loadPlugins || info->pPlugin) {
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
        const PluginInfo *info = entry.second;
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

int PluginManager::getPluginModuleCount(const std::string &path) const {
    auto it = loadedPlugins.find(path);
    if (it == loadedPlugins.end()) {
        return 0;
    }

    return getAuxiliaryModuleCount(it->second);
}

std::vector<MPQDRAFTPLUGINMODULE> PluginManager::getPluginModules(const std::string &path) const {
    std::vector<MPQDRAFTPLUGINMODULE> modules;

    auto it = loadedPlugins.find(path);
    if (it == loadedPlugins.end()) {
        return modules;  // Empty vector if plugin not found
    }

    PluginInfo *info = it->second;
    if (!ensureLoaded(info)) {
        return modules;
    }

    modules.resize(1);

    // First entry: the plugin DLL itself (dwModuleID=0, bExecute=TRUE)
    modules[0].dwComponentID = info->dwPluginID;
    modules[0].dwModuleID = 0;
    modules[0].bExecute = 1;
    strncpy(modules[0].szModuleFileName, info->strFileName.c_str(), MPQDRAFT_MAX_PATH - 1);
    modules[0].szModuleFileName[MPQDRAFT_MAX_PATH - 1] = '\0';

    // Get auxiliary modules (if any)
    if (!getAuxiliaryModules(info, modules) || !removeRepeatedModules(modules).empty()) {
        // Failed to get auxiliary modules - return just the plugin DLL
        modules.resize(1);
    }

    return modules;
}
