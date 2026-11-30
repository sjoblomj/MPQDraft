/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PatchTarget.h : The one description of a program to patch, and how: the game
// table gives one for each of its games' programs, the wizards and the command
// line fill one in, the patch wizard remembers them, and the launcher
// (GameLauncher.h) and the SEMPQ creator take them. A SEMPQ keeps it in its
// stub's settings (sempq/SEMPQData.h).

#ifndef PATCHTARGET_H
#define PATCHTARGET_H

#include <cstdint>
#include <string>

struct SupportedGame;
struct GameComponent;

// All text is in the system code page
struct PatchTarget
{
	// How the program to start is found: through the registry, which a SEMPQ
	// does on the player's computer, or by its path
	bool useRegistry = false;
	std::string registryKey;
	std::string registryValue;
	// Whether the registry value is the program's path, rather than its folder
	bool valueIsFullPath = false;
	// With the registry's folder: the program to start, by its file name
	std::string spawnFileName;
	// Without the registry: the program to start. In a SEMPQ, a relative path
	// is taken from the SEMPQ's own folder.
	std::string programPath;

	// The program the MPQs and plugins are for, by its file name beside the one
	// started, which starts it in turn, as a launcher does. Empty for the one
	// started.
	std::string targetFileName;
	// How many times the target is started before the one that's patched
	int shuntCount = 0;
	uint32_t flags = 0;		// MPQD_*
	// What the program is started with after its own path
	std::string parameters;
};

// A supported game's program, found through its game's registry entry, as a
// SEMPQ for it finds it, with the table's shunt count and flags
PatchTarget patchTargetForComponent(const SupportedGame& game, const GameComponent& component);

// A program by its path, made full from the current folder, with no flags. Diablo II and Warcraft III are started
// through a launcher, which starts the game: for such a launcher, the target is
// the game beside it (see launchedGameFileName).
PatchTarget patchTargetForPath(const std::string& programPath);

// As patchTargetForPath, for a SEMPQ: a launcher's game is known by the
// launcher's file name alone (see launcherGameFileName), as the SEMPQ may be
// made where the game isn't. Its stub patches the launcher itself where the
// player has no game beside it.
PatchTarget sempqTargetForPath(const std::string& programPath);

// For a target found by its path: the path of the program the MPQs and plugins
// are for, which is the target file beside the program, or the program itself
std::string targetProgramPath(const PatchTarget& target);

#endif // PATCHTARGET_H
