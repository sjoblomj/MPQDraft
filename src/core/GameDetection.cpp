/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "core/GameDetection.h"
#include "core/PatcherFlags.h"
#include <map>
#include <set>
#include "core/System.h"

// Paths in this file are UTF-8, as they come from wide registry values and end up in the GUI

// Determines whether a game is installed by checking for its registry entries,
// in HKEY_CURRENT_USER and HKEY_LOCAL_MACHINE
static bool isGameInstalled(const std::string& registryKey, const std::string& registryValue) {
    return !registryStrings(registryKey, registryValue).empty();
}

// Locates an installed game component file path through the game's registry entry
// Returns the full path to the component if found, empty string otherwise
std::string locateComponent(const std::string& registryKey, const std::string& registryValue, const std::string& fileName) {
    for (const std::string& installPath : registryStrings(registryKey, registryValue)) {
        std::string fullPath = installPath;
        if (!fullPath.empty() && fullPath.back() != '\\' && fullPath.back() != '/')
            fullPath += '\\';
        fullPath += fileName;
        if (fileExistsUtf8(fullPath))
            return fullPath;
    }
    return std::string();
}

// Get list of installed games (only games that are actually detected on the system)
std::vector<const SupportedGame*> getInstalledGames() {

    // We need to store the games somewhere persistent since we're returning pointers
    static std::vector<SupportedGame> supportedGames = getSupportedGames();
    std::vector<const SupportedGame*> installedGames;

    for (const SupportedGame& game : supportedGames) {
        if (isGameInstalled(game.registryKey, game.registryValue)) {
            installedGames.push_back(&game);
        }
    }

    return installedGames;
}

// Helper to generate display name for a game component
static std::string generateDisplayName(const SupportedGame& game, const GameComponent& component) {
    if (game.components.size() == 1) {
        return game.gameName;
    }
    return game.gameName + " - " + component.componentName;
}

// Helper to check if a display name exists in gamedata (all supported games, not just installed)
static bool isDisplayNameInGameData(const std::string& displayName, std::string* outIconName = nullptr) {
    std::vector<SupportedGame> allGames = getSupportedGames();
    for (const SupportedGame& game : allGames) {
        for (const GameComponent& component : game.components) {
            std::string name = generateDisplayName(game, component);
            if (name == displayName) {
                if (outIconName) {
                    *outIconName = component.iconName;
                }
                return true;
            }
        }
    }
    return false;
}


ApplicationData supportedGameApplication(const SupportedGame& game, const GameComponent& component,
                                         const std::string& executablePath) {
    ApplicationData data;
    data.displayText = generateDisplayName(game, component);
    data.iconName = component.iconName;
    // The game's settings, found by its path rather than the registry. The
    // table's shunt count is for SEMPQs. The patch wizard starts the game
    // itself and patches every copy of it, as in 2009; waiting for a restart
    // would patch nothing if the game doesn't restart.
    const PatchTarget fromTable = patchTargetForComponent(game, component);
    data.target = PatchTarget();
    data.target.programPath = executablePath;
    data.target.flags = fromTable.flags;
    data.target.shuntCount = 0;
    return data;
}

// Build a merged list of applications from installed games and user overrides
// - Starts with installed games from getInstalledGames()
// - Applies overrides from the provided list (matching by displayText)
// - Adds new entries for overrides that don't match any installed game
//
// The caller is responsible for providing as many sets of overrides as desired,
// and can thus use whatever source they want for overrides (Windows registry, settings files, etc.)
std::vector<ApplicationEntry> buildInstalledApplicationList(const std::vector<ApplicationData>& overrides) {
    return buildApplicationList(getInstalledGames(), overrides);
}

std::vector<ApplicationEntry> buildApplicationList(const std::vector<const SupportedGame*>& installedGames,
                                                   const std::vector<ApplicationData>& overrides) {
    std::vector<ApplicationEntry> result;

    // Build a map of overrides by displayText for quick lookup
    std::map<std::string, const ApplicationData*> overrideMap;
    for (const ApplicationData& override : overrides) {
        overrideMap[override.displayText] = &override;
    }

    // Track which overrides have been applied
    std::set<std::string> appliedOverrides;

    // Process installed games
    for (const SupportedGame* game : installedGames) {
        for (const GameComponent& component : game->components) {
            std::string displayName = generateDisplayName(*game, component);

            ApplicationEntry entry;
            entry.isSupportedGame = true;

            // Check if there's an override for this game
            auto it = overrideMap.find(displayName);
            if (it != overrideMap.end()) {
                // Apply override
                const ApplicationData* override = it->second;
                entry.data = *override;
                entry.isOverridden = true;
                // Saved without an icon of its own, it keeps the game's
                entry.data.iconName = component.iconName;
                appliedOverrides.insert(displayName);
            } else {
                // Use default values from gamedata
                std::string componentPath = locateComponent(
                        game->registryKey, game->registryValue, component.fileName);

                if (componentPath.empty()) {
                    // Skip components that can't be located
                    continue;
                }

                entry.data = supportedGameApplication(*game, component, componentPath);
                entry.isOverridden = false;
            }

            result.push_back(entry);
        }
    }

    // Add overrides that weren't applied to installed games (custom apps or uninstalled games)
    for (const ApplicationData& override : overrides) {
        if (appliedOverrides.find(override.displayText) != appliedOverrides.end()) {
            continue;  // Already processed
        }

        ApplicationEntry entry;
        entry.data = override;
        entry.isOverridden = true;

        // Check if this is a known game in gamedata (even if not installed)
        // If it's in gamedata, it has the game's icon, for when it has none of its own
        entry.isSupportedGame = isDisplayNameInGameData(override.displayText, &entry.data.iconName);

        result.push_back(entry);
    }

    return result;
}

std::string locateInstalledProgram(const GameComponent& component) {
    for (const SupportedGame& game : getSupportedGames()) {
        for (const GameComponent& candidate : game.components) {
            if (candidate.targetFileName == component.targetFileName && candidate.aliases == component.aliases) {
                return locateComponent(game.registryKey, game.registryValue, component.targetFileName);
            }
        }
    }
    return std::string();
}

static std::string lowerCase(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
    }
    return text;
}

// Where the program's file name starts
static size_t fileNameStart(const std::string& programPath) {
    const size_t separator = programPath.find_last_of("\\/");
    return separator == std::string::npos ? 0 : separator + 1;
}

std::string launcherGameFileName(const std::string& programPath) {
    const std::string fileName = lowerCase(programPath.substr(fileNameStart(programPath)));
    for (const SupportedGame& game : getSupportedGames()) {
        for (const GameComponent& component : game.components) {
            if (lowerCase(component.fileName) == fileName && lowerCase(component.targetFileName) != fileName) {
                return component.targetFileName;
            }
        }
    }
    return std::string();
}

std::string patchTargetForProgram(const std::string& programPath) {
    const size_t nameStart = fileNameStart(programPath);
    const std::string fileName = lowerCase(programPath.substr(nameStart));

    for (const SupportedGame& game : getSupportedGames()) {
        for (const GameComponent& component : game.components) {
            if (lowerCase(component.fileName) != fileName || lowerCase(component.targetFileName) == fileName) {
                continue;
            }

            // Only with the game beside it. A launcher on its own is patched itself, as any other program.
            const std::string targetPath = programPath.substr(0, nameStart) + component.targetFileName;
            if (fileExists(targetPath)) {
                return targetPath;
            }
        }
    }
    return programPath;
}

std::string launchedGameFileName(const std::string& programPath) {
    const std::string targetPath = patchTargetForProgram(programPath);
    if (targetPath == programPath) {
        return std::string();
    }
    return targetPath.substr(targetPath.find_last_of("\\/") + 1);
}
