/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// SEMPQParamsBuilder.cpp : A SEMPQ's target and parameters (see SEMPQParamsBuilder.h)

#include "sempq/SEMPQParamsBuilder.h"
#include "core/GameData.h"
#include "core/PatcherFlags.h"
#include "sempq/SEMPQCreator.h"

bool buildSEMPQTarget(const SEMPQTargetSettings& settings, PatchTarget& target, CoreMessage& errorMessage)
{
    switch (settings.mode) {
        case SEMPQTargetMode::SupportedGame: {
            if (!settings.component) {
                errorMessage = CoreMessage(CoreMessageCode::NoGameComponent);
                return false;
            }
            const SupportedGame* game = gameOf(settings.component);
            if (!game) {
                errorMessage = CoreMessage(CoreMessageCode::InternalError, {"could not find parent game for selected component"});
                return false;
            }
            target = patchTargetForComponent(*game, *settings.component);
            // The flags the settings have a say in start out as the table's
            target.flags &= ~(uint32_t)(MPQD_EXTENDED_REDIR | MPQD_NO_SPAWNING);
            break;
        }

        case SEMPQTargetMode::CustomRegistry:
            if (settings.registryKey.empty()) {
                errorMessage = CoreMessage(CoreMessageCode::RegistryKeyEmpty);
                return false;
            }
            if (settings.registryValue.empty()) {
                errorMessage = CoreMessage(CoreMessageCode::RegistryValueEmpty);
                return false;
            }
            // With the program's path in the registry, the file names come from it
            if (!settings.valueIsFullPath && settings.spawnFileName.empty()) {
                errorMessage = CoreMessage(CoreMessageCode::ExeFileNameEmpty);
                return false;
            }
            if (!settings.valueIsFullPath && settings.targetFileName.empty()) {
                errorMessage = CoreMessage(CoreMessageCode::TargetFileNameEmpty);
                return false;
            }
            target = PatchTarget();
            target.useRegistry = true;
            target.registryKey = settings.registryKey;
            target.registryValue = settings.registryValue;
            target.valueIsFullPath = settings.valueIsFullPath;
            target.spawnFileName = settings.spawnFileName;
            target.targetFileName = settings.targetFileName;
            break;

        case SEMPQTargetMode::CustomTarget:
            if (settings.programPath.empty()) {
                errorMessage = CoreMessage(CoreMessageCode::CustomTargetEmpty);
                return false;
            }
            // Diablo II and Warcraft III are started through a launcher, and the game itself is what's patched, where the player has it
            target = sempqTargetForPath(settings.programPath);
            break;

        default:
            errorMessage = CoreMessage(CoreMessageCode::InternalError, {"unknown target mode"});
            return false;
    }

    target.parameters = settings.parameters;
    target.shuntCount = settings.shuntCount;
    if (settings.extendedRedir) {
        target.flags |= MPQD_EXTENDED_REDIR;
    }
    if (settings.noSpawning) {
        target.flags |= MPQD_NO_SPAWNING;
    }
    return true;
}

bool buildSEMPQParams(
    const SEMPQBasicSettings& basicSettings,
    const SEMPQTargetSettings& targetSettings,
    const std::vector<MPQDRAFTPLUGINMODULE>& pluginModules,
    SEMPQCreationParams& params,
    CoreMessage& errorMessage)
{
    params.sempqName = basicSettings.sempqName;
    params.mpqPath = basicSettings.mpqPath;
    params.iconPath = basicSettings.iconPath;
    params.outputPath = basicSettings.outputPath;
    params.pluginModules = pluginModules;
    return buildSEMPQTarget(targetSettings, params.target, errorMessage);
}
