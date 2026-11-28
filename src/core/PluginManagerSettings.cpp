/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginManagerSettings.cpp : PluginManager's part for new-style plugins'
// settings: given as text, resolved against what the plugin declares, and
// written as the modules that carry them into the game

#include "core/PluginManager.h"
#include "core/PluginManagerDetail.h"
#include "core/PluginSettings.h"
#include "core/ProgramVersion.h"
#include "core/GameData.h"
#include "core/PatcherLimits.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#ifdef _WIN32
#include <windows.h>
#include <shlwapi.h>
#include "core/PluginLoader.h"
#include "core/TextEncoding.h"
#endif

using namespace PluginManagerDetail;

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
