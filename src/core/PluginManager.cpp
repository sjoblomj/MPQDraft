/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginManager.cpp : Implementation of frontend-free plugin management

#include "core/PluginManager.h"
#include "core/PluginManagerDetail.h"

using namespace PluginManagerDetail;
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
std::string PluginManagerDetail::utf8Path(const std::string &path) {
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
bool PluginManagerDetail::ensureLoaded(PluginInfo *info) {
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

// Helper function to get the number of auxiliary modules for a plugin
int PluginManagerDetail::getAuxiliaryModuleCount(PluginInfo *info) {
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
bool PluginManagerDetail::ensureLoaded(PluginInfo *info) {
    (void)info;
    return false;
}

bool PluginManager::configurePlugin(const std::string &path, void *hwnd) {
    // Plugin configuration is not available on non-Windows platforms
    (void)path;
    (void)hwnd;
    return false;
}

// Helper function to get the number of auxiliary modules for a plugin
// Returns 0 on non-Windows
int PluginManagerDetail::getAuxiliaryModuleCount(PluginInfo *info) {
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
std::string PluginManagerDetail::toLowerAscii(std::string text) {
    for (char &c : text) {
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
    }
    return text;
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
