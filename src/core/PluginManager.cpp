/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginManager.cpp : The plugins added, loading them, and their modules

#include "core/PluginManager.h"
#include "core/PluginManagerDetail.h"
#include "core/CodePageText.h"
#include "core/PluginDescription.h"

using namespace PluginManagerDetail;
#include "core/System.h"
#include "core/LaunchErrors.h"
#include "core/PluginSettings.h"
#include "core/GameData.h"
#include <fstream>
#include "core/PatcherLimits.h"  // For MAX_MPQDRAFT_PLUGINS, MAX_AUXILIARY_MODULES
#include <cstring>
#include <cstdio>
#include "core/PluginLoader.h"
#include "core/TextEncoding.h"

// A path in the system code page, in UTF-8, for a message
std::string PluginManagerDetail::utf8Path(const std::string &path) {
    return ansiToUtf8(path);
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
            if (!equalsIgnoringCase(modules[earlier].szModuleFileName, modules[i].szModuleFileName, 0)) {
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

static bool LoadPluginCode(PluginInfo &pluginInfo, CoreMessage &error);

bool PluginManager::LoadPluginInfo(const char* fileName, PluginInfo &pluginInfo, CoreMessage &error) {
    // A new-style plugin's description is read first, without running any of its
    // code, so a plugin MPQDraft can't use is refused before it runs
    bool hasDescription = false;
    std::string descriptionText;
    if (!ReadPluginDescriptionText(fileName, hasDescription, descriptionText, error)) {
        return false;
    }
    if (hasDescription && !ParsePluginDescription(descriptionText, GetMPQDraftVersion(), pluginInfo.description, error)) {
        return false;
    }
    pluginInfo.strFileName = fileName;

    // The description says all MPQDraft needs to list it, in the language MPQDraft
    // is shown in, if it has that. See ensureLoaded for its code.
    if (hasDescription) {
        pluginInfo.description = LocalizePluginDescription(pluginInfo.description, GetPluginLanguage(MPQDRAFT_HOST_SETUP));
        pluginInfo.strPluginName = pluginInfo.description.name;
        return true;
    }

    // An old-style plugin has to be loaded to learn its name
    return LoadPluginCode(pluginInfo, error);
}

static bool LoadPluginCode(PluginInfo &pluginInfo, CoreMessage &error) {
	const bool hasDescription = !pluginInfo.description.id.empty();

	// The DLLs the plugin imports are looked for beside it first, as it may ship some of its own
	unsigned long systemError = 0;
	pluginInfo.hDLLModule = loadLibrary(pluginInfo.strFileName, true, systemError);
	if (!pluginInfo.hDLLModule) {
		// Windows knows why, such as a DLL the plugin needs that isn't there
		error = CoreMessage::plain(ansiToUtf8(describeSystemError(systemError, systemErrorText(systemError, pluginInfo.strFileName))));
		return false;
	}

	pluginInfo.pPlugin = LoadPlugin(pluginInfo.hDLLModule, MPQDRAFT_HOST_SETUP, nullptr, nullptr);
	if (pluginInfo.pPlugin && pluginInfo.pPlugin->IsNewStyle() != hasDescription) {
		error = CoreMessage(hasDescription ? CoreMessageCode::PluginWithoutEntryPoint : CoreMessageCode::PluginWithoutDescription);
		delete pluginInfo.pPlugin;
		pluginInfo.pPlugin = nullptr;
	}
	if (!pluginInfo.pPlugin) {
		freeLibrary(pluginInfo.hDLLModule);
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

	CoreMessage error;
	if (LoadPluginCode(*info, error)) {
		return true;
	}
	info->bLoadFailed = true;
	info->loadError = CoreMessage(CoreMessageCode::PluginNotLoaded, {info->strPluginName},
		{error.empty() ? CoreMessage(CoreMessageCode::PluginNotLoadedReason) : error});
	return false;
}

bool PluginManager::configurePlugin(const std::string &path, void *hwnd) {
    auto it = loadedPlugins.find(path);
	if (it == loadedPlugins.end()) {
		return false;
	}

	// New-style plugins have nothing to configure this way, so aren't loaded for it
	PluginInfo *info = it->second.get();
	if (!info->description.id.empty()) {
		return true;
	}
	if (!ensureLoaded(info)) {
		return false;
	}

	return info->pPlugin->Configure(static_cast<HWND>(hwnd));
}

int PluginManagerDetail::getAuxiliaryModuleCount(PluginInfo *info) {
    if (ensureLoaded(info)) {
		return static_cast<int>(info->pPlugin->CountModules());
	}
    return 0;
}

// Appends a plugin's modules. One that gives inconsistent counts has failed.
static bool getAuxiliaryModules(PluginInfo *info, std::vector<MPQDRAFTPLUGINMODULE> &modules, std::string &reason) {
    if (!ensureLoaded(info)) {
        return false;
    }
    return info->pPlugin->GetModules(modules, reason);
}

PluginInfo::~PluginInfo() {
    delete pPlugin;
    freeLibrary(hDLLModule);
}

std::string PluginInfo::idText() const {
    if (!description.id.empty()) {
        return description.id;
    }
    char number[16];
    snprintf(number, sizeof(number), "0x%08X", (unsigned int)dwPluginID);
    return number;
}

bool PluginManager::getPluginModules(const std::string &path, std::vector<MPQDRAFTPLUGINMODULE> &modules, CoreMessage &error) {
    error.clear();
    auto it = loadedPlugins.find(path);
    if (it == loadedPlugins.end()) {
        error = CoreMessage(CoreMessageCode::PluginNotAdded);
        return false;
    }
    PluginInfo *info = it->second.get();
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

    std::string reason;
    if (!getAuxiliaryModules(info, found, reason)) {
        error = CoreMessage(CoreMessageCode::PluginFilesFailed);
        if (!reason.empty()) {
            error.details.push_back(IsValidUtf8(reason) ? CoreMessage::plain(reason) : CoreMessage(CoreMessageCode::PluginMessageNotUtf8));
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
}

bool PluginManager::addPlugin(const std::string &path, CoreMessage &errorMessage) {
    // Added already: nothing to do, unless it was refused, which it is again, for the same reason
    if (loadedPlugins.find(path) != loadedPlugins.end()) {
        return true;
    }
    auto failed = failedPlugins.find(path);
    if (failed != failedPlugins.end()) {
        errorMessage = failed->second;
        return false;
    }

    std::unique_ptr<PluginInfo> info(new PluginInfo());
    CoreMessage reason;
    if (!LoadPluginInfo(path.c_str(), *info, reason)) {
        errorMessage = CoreMessage(CoreMessageCode::FailedToLoadPlugin, {utf8Path(path)},
            {reason.empty() ? CoreMessage(CoreMessageCode::PluginNotLoadedReason) : reason});
        failedPlugins[path] = errorMessage;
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

    loadedPlugins[path] = std::move(info);
    return true;
}

bool PluginManager::removePlugin(const std::string &path) {
    // Its plugin is deleted, and its DLL freed, with it
    return loadedPlugins.erase(path) || failedPlugins.erase(path);
}

void PluginManager::clear() {
    loadedPlugins.clear();
    failedPlugins.clear();
}

void PluginManager::unloadNewStylePlugins() {
    for (auto &plugin : loadedPlugins) {
        PluginInfo &info = *plugin.second;
        if (info.pPlugin && info.pPlugin->IsNewStyle()) {
            delete info.pPlugin;
            info.pPlugin = nullptr;
            freeLibrary(info.hDLLModule);
            info.hDLLModule = nullptr;
        }
    }
}

void PluginManager::forgetRefusals() {
    for (auto &plugin : loadedPlugins) {
        plugin.second->refusedProgram.clear();
        plugin.second->refusal.clear();
    }
}

const PluginInfo* PluginManager::getPluginInfo(const std::string &path) const {
    auto it = loadedPlugins.find(path);
    if (it != loadedPlugins.end()) {
        return it->second.get();
    }
    return nullptr;
}

bool PluginManager::isPluginLoaded(const std::string &path) const {
    return loadedPlugins.find(path) != loadedPlugins.end();
}
