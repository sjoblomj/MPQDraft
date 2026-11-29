/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Functions for locating installed games
#if !defined(GAMEDETECTION_H)
#define GAMEDETECTION_H

#include "core/GameData.h"
#include "core/PatchTarget.h"
#include "core/PatcherFlags.h"
#include <string>
#include <vector>

// An application the patch wizard lists: a supported game's program, or one the
// user named. Its text is UTF-8, as the GUI keeps it, also in its target.
struct ApplicationData {
    std::string displayText;
    // Found by its path, as the patch wizard starts it. Extended redirection
    // starts out on.
    PatchTarget target = withExtendedRedir();
    std::string iconPath;   // The user's own icon file, or empty
    std::string iconName;   // A supported game's icon, as GameComponent names it, or empty

    static PatchTarget withExtendedRedir() {
        PatchTarget target;
        target.flags = MPQD_EXTENDED_REDIR;
        return target;
    }
};

// Result entry with status metadata
struct ApplicationEntry {
    ApplicationData data;
    bool isOverridden = false;    // User has modified this from defaults
    bool isSupportedGame = false; // Exists in gamedata (determines "Reset" vs "Remove")
};

// Registry/game detection functions (Windows only, returns false on other platforms)

// Locates an installed game component file path through the game's registry entry
// Returns the full path to the component if found, empty string otherwise
std::string locateComponent(const std::string& registryKey, const std::string& registryValue, const std::string& fileName);

// The program to patch when the given one is started, both by their paths in
// the system code page. Diablo II and Warcraft III are started through a
// launcher, which starts the game itself: for a launcher by its file name, as
// "Diablo II.exe", with its game beside it, as "Game.exe", that's the game.
// Any other program is patched itself.
std::string patchTargetForProgram(const std::string& programPath);

// The file name of the game that a launcher starts, as patchTargetForProgram
// finds it beside the launcher, or an empty string for a program that's
// patched itself.
std::string launchedGameFileName(const std::string& programPath);

// The file name of the game that a launcher by this file name starts, whether or
// not it's there, or an empty string for any other program. A SEMPQ goes by
// this, as it may be made where the game isn't, and its stub looks for the game
// on the player's computer.
std::string launcherGameFileName(const std::string& programPath);

// The program of a supported game's component as installed on this computer, in
// UTF-8, found through its game's registry entry, or an empty string if it isn't
std::string locateInstalledProgram(const GameComponent& component);

// Get list of installed games (only games that are actually detected on the system)
std::vector<const SupportedGame*> getInstalledGames();

// The patch wizard's settings for a supported game's component, found at executablePath
ApplicationData supportedGameApplication(const SupportedGame& game, const GameComponent& component,
                                         const std::string& executablePath);

// Build a merged list of applications from installed games and user overrides
// - Starts with installed games from getInstalledGames()
// - Applies overrides from the provided list (matching by displayText)
// - Adds new entries for overrides that don't match any installed game
//
// The caller is responsible for providing as many sets of overrides as desired,
// and can thus use whatever source they want for overrides (Windows registry, settings files, etc.)
std::vector<ApplicationEntry> buildInstalledApplicationList(const std::vector<ApplicationData>& overrides);

// The same, with the installed games given rather than looked up
std::vector<ApplicationEntry> buildApplicationList(const std::vector<const SupportedGame*>& installedGames,
                                                   const std::vector<ApplicationData>& overrides);

#endif // GAMEDETECTION_H
