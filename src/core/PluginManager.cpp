/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginManager.cpp : Implementation of frontend-free plugin management

#include "PluginManager.h"
#include "../dll/PatcherLimits.h"  // For MAX_MPQDRAFT_PLUGINS, MAX_AUXILIARY_MODULES
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#include "PluginLoader.h"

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

    // Load the plugin's module
	pluginInfo.hDLLModule = LoadLibrary(fileName);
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
		pluginInfo.description = PluginDescription();
		return false;
	}

	if (hasDescription) {
		pluginInfo.pPlugin->SetName(pluginInfo.description.name);
	}
	pluginInfo.dwPluginID = pluginInfo.pPlugin->GetID();
	pluginInfo.strPluginName = pluginInfo.pPlugin->GetName();
	pluginInfo.strFileName = fileName;
	return true;
}

bool PluginManager::configurePlugin(const std::string &path, void *hwnd) {
    auto it = loadedPlugins.find(path);
	if (it == loadedPlugins.end()) {
		return false;
	}

	const PluginInfo *info = it->second;
	if (!info || !info->pPlugin) {
		return false;
	}

	return info->pPlugin->Configure((HWND)hwnd);
}

bool PluginManager::isPluginReadyForPatch(const std::string &path, std::string &reason) const {
    reason.clear();
    const PluginInfo *info = getPluginInfo(path);
    if (!info || !info->pPlugin) {
        return false;
    }
    if (info->pPlugin->ReadyForPatch()) {
        return true;
    }
    reason = info->pPlugin->GetErrorMessage();
    return false;
}

// Helper function to get the number of auxiliary modules for a plugin
static int getAuxiliaryModuleCount(const PluginInfo *info) {
    if (info && info->pPlugin) {
		return static_cast<int>(info->pPlugin->CountModules());
	}
    return 0;
}

// Helper function to get auxiliary modules for a plugin
// Appends the modules to the provided vector. A plugin that gives inconsistent
// counts is treated as failing.
static bool getAuxiliaryModules(const PluginInfo *info, std::vector<MPQDRAFTPLUGINMODULE> &modules) {
    if (!info || !info->pPlugin) {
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

bool PluginManager::configurePlugin(const std::string &path, void *hwnd) {
    // Plugin configuration is not available on non-Windows platforms
    (void)path;
    (void)hwnd;
    return false;
}

bool PluginManager::isPluginReadyForPatch(const std::string &path, std::string &reason) const {
    (void)path;
    reason.clear();
    return false;
}

// Helper function to get the number of auxiliary modules for a plugin
// Returns 0 on non-Windows
static int getAuxiliaryModuleCount(const PluginInfo *info) {
    (void)info;  // Suppress unused parameter warning
    return 0;
}

// Helper function to get auxiliary modules for a plugin
// Returns true on non-Windows (no modules to get)
static bool getAuxiliaryModules(const PluginInfo *info, std::vector<MPQDRAFTPLUGINMODULE> &modules) {
    (void)info;
    (void)modules;
    return true;  // No modules on non-Windows
}

// The DLL can only be unloaded on Windows.
void freePluginInfo(PluginInfo *info) {
    delete info;
}
#endif


bool PluginManager::addPlugin(const std::string &path, std::string &errorMessage) {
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
        errorMessage = "Failed to load plugin '" + path + "'. " + (reason.empty()
            ? "The file may not be a valid MPQDraft plugin, or it may be missing required dependencies."
            : reason);
        return false;
    }

#ifdef _WIN32
    // New-style plugins don't choose a number, so each gets its own
    if (info->pPlugin->IsNewStyle()) {
        if (nextComponentNumber == MPQDRAFT_COMPONENT) {
            nextComponentNumber++;
        }
        info->pPlugin->SetID(nextComponentNumber++);
        info->dwPluginID = info->pPlugin->GetID();
    }
#endif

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
        const std::vector<std::string> &selectedPaths) const {

    ValidationResult result;
    result.valid = true;
    result.selectedCount = 0;
    result.totalModules = 0;
    result.errorMessage = "";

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

        // Each plugin counts as 1 module (the plugin DLL itself)
        result.totalModules++;

        // Get the plugin info to count auxiliary modules
        const PluginInfo *info = it->second;
        result.totalModules += getAuxiliaryModuleCount(info);

        auto sameID = info->description.id.empty() ? byID.end() : byID.find(info->description.id);
        if (sameID != byID.end() && result.valid) {
            result.valid = false;
            result.errorMessage = "The plugins '" + sameID->second->strPluginName + "' and '" + info->strPluginName +
                                  "' can't be used together, as they're the same plugin. Choose only one of them.";
        }
        if (!info->description.id.empty()) {
            byID[info->description.id] = info;
        }

        auto other = byNumber.find(info->dwPluginID);
        if (other != byNumber.end() && result.valid) {
            result.valid = false;
            result.errorMessage = "The plugins '" + other->second->strPluginName + "' and '" + info->strPluginName +
                                  "' can't be used together, as they have the same ID. They may be two copies of the same plugin.";
        }
        byNumber[info->dwPluginID] = info;
    }

    // Check limits
    if (!result.valid) {
        // Two plugins with the same number, as set above
    } else if (result.selectedCount > MAX_MPQDRAFT_PLUGINS) {
        result.valid = false;
        result.errorMessage = "Too many plugins selected. Maximum allowed: " +
                              std::to_string(MAX_MPQDRAFT_PLUGINS);
    } else if (result.totalModules > MAX_AUXILIARY_MODULES) {
        result.valid = false;
        result.errorMessage = "Too many plugin modules. Plugins and their auxiliary modules exceed the limit. "
                              "Maximum allowed: " + std::to_string(MAX_AUXILIARY_MODULES);
    }

    return result;
}

int PluginManager::getPluginModuleCount(const std::string &path) const {
    auto it = loadedPlugins.find(path);
    if (it == loadedPlugins.end()) {
        return 0;
    }

    const PluginInfo *info = it->second;
    return getAuxiliaryModuleCount(info);
}

std::vector<MPQDRAFTPLUGINMODULE> PluginManager::getPluginModules(const std::string &path) const {
    std::vector<MPQDRAFTPLUGINMODULE> modules;

    auto it = loadedPlugins.find(path);
    if (it == loadedPlugins.end()) {
        return modules;  // Empty vector if plugin not found
    }

    const PluginInfo *info = it->second;
    if (!info) {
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
    if (!getAuxiliaryModules(info, modules)) {
        // Failed to get auxiliary modules - return just the plugin DLL
        modules.resize(1);
    }

    return modules;
}
