/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// SEMPQParamsBuilder.h : A SEMPQ's target and parameters, from what the SEMPQ
// wizard's pages or the command line give, which both build them with. Text is
// as the front end has it: the wizard's is UTF-8 until it's converted to the
// system code page afterwards, and the command line's is in it already.

#ifndef SEMPQPARAMSBUILDER_H
#define SEMPQPARAMSBUILDER_H

#include <string>
#include <vector>
#include "core/CoreMessage.h"
#include "core/MPQDraftPlugin.h"
#include "core/PatchTarget.h"

struct GameComponent;
struct SEMPQCreationParams;

// How the SEMPQ finds the program it starts
enum class SEMPQTargetMode {
    SupportedGame,   // Through a supported game's registry entry
    CustomRegistry,  // Through a registry entry given
    CustomTarget     // By its path
};

// The SEMPQ's own settings
struct SEMPQBasicSettings {
    std::string sempqName;
    std::string mpqPath;
    std::string iconPath;
    std::string outputPath;
};

// The program the SEMPQ is for, and how it's started
struct SEMPQTargetSettings {
    SEMPQTargetMode mode = SEMPQTargetMode::SupportedGame;

    // SupportedGame: one of getSupportedGames()' components
    const GameComponent* component = nullptr;

    // CustomRegistry. With the program's path in the registry, there are no file names.
    std::string registryKey;
    std::string registryValue;
    bool valueIsFullPath = false;
    std::string spawnFileName;   // The program to start
    std::string targetFileName;  // The program to patch

    // CustomTarget. A launcher's game, beside it, is the one patched.
    std::string programPath;

    // Every mode. A supported game's start out as the table's.
    std::string parameters;
    bool extendedRedir = false;
    bool noSpawning = false;
    int shuntCount = 0;
};

// The target, or false with why it can't be made, such as a registry entry
// without a key
bool buildSEMPQTarget(const SEMPQTargetSettings& settings, PatchTarget& target, CoreMessage& errorMessage);

// The parameters a SEMPQ is made with: the settings, the target and the plugins
bool buildSEMPQParams(
    const SEMPQBasicSettings& basicSettings,
    const SEMPQTargetSettings& targetSettings,
    const std::vector<MPQDRAFTPLUGINMODULE>& pluginModules,
    SEMPQCreationParams& params,
    CoreMessage& errorMessage
);

#endif // SEMPQPARAMSBUILDER_H
