/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// sempqparamsbuilder.cpp - Implementation of SEMPQ parameter building logic

#include "app/gui/helpers/sempqparamsbuilder.h"
#include "core/GameData.h"
#include "core/PatcherFlags.h"
#include "sempq/SEMPQCreator.h"

bool SEMPQParamsBuilder::buildParams(
    const SEMPQBasicSettings& basicSettings,
    const SEMPQTargetSettings& targetSettings,
    const std::vector<MPQDRAFTPLUGINMODULE>& pluginModules,
    SEMPQCreationParams& outParams,
    CoreMessage& errorMessage)
{
    // Copy basic settings
    outParams.sempqName = basicSettings.sempqName;
    outParams.mpqPath = basicSettings.mpqPath;
    outParams.iconPath = basicSettings.iconPath;
    outParams.outputPath = basicSettings.outputPath;
    outParams.target.parameters = basicSettings.parameters;

    // Copy plugin modules
    outParams.pluginModules = pluginModules;

    // Build target-specific parameters based on mode
    switch (targetSettings.mode) {
        case SEMPQTargetMode::SUPPORTED_GAME:
            return buildSupportedGameParams(targetSettings, outParams, errorMessage);

        case SEMPQTargetMode::CUSTOM_REGISTRY:
            return buildCustomRegistryParams(targetSettings, outParams, errorMessage);

        case SEMPQTargetMode::CUSTOM_PATH:
            return buildCustomPathParams(targetSettings, outParams, errorMessage);

        default:
            errorMessage = CoreMessage(CoreMessageCode::InternalError, {"unknown target mode"});
            return false;
    }
}

bool SEMPQParamsBuilder::buildSupportedGameParams(
    const SEMPQTargetSettings& targetSettings,
    SEMPQCreationParams& params,
    CoreMessage& errorMessage)
{
    // Validate that we have a selected component
    if (!targetSettings.selectedComponent) {
        errorMessage = CoreMessage(CoreMessageCode::NoGameComponent);
        return false;
    }

    const GameComponent* component = targetSettings.selectedComponent;

    // Find the parent game to get registry information
    // We need to search through all supported games to find which one contains this component
    for (const SupportedGame& game : getSupportedGames()) {
        for (const GameComponent& comp : game.components) {
            // Compare by component name and file name to find the match
            if (comp.componentName == component->componentName &&
                comp.fileName == component->fileName) {
                const std::string parameters = params.target.parameters;
                params.target = patchTargetForComponent(game, comp);
                params.target.parameters = parameters;
                // The page's own choice, which starts out as the table's
                params.target.flags &= ~(uint32_t)MPQD_EXTENDED_REDIR;
                if (targetSettings.extendedRedir) {
                    params.target.flags |= MPQD_EXTENDED_REDIR;
                }
                return true;
            }
        }
    }

    errorMessage = CoreMessage(CoreMessageCode::InternalError, {"could not find parent game for selected component"});
    return false;
}

bool SEMPQParamsBuilder::buildCustomRegistryParams(
    const SEMPQTargetSettings& targetSettings,
    SEMPQCreationParams& params,
    CoreMessage& errorMessage)
{
    // Validate required fields
    if (targetSettings.customRegistryKey.empty()) {
        errorMessage = CoreMessage(CoreMessageCode::RegistryKeyEmpty);
        return false;
    }

    if (targetSettings.customRegistryValue.empty()) {
        errorMessage = CoreMessage(CoreMessageCode::RegistryValueEmpty);
        return false;
    }

    // When valueIsFullPath is false, we need the exe and target filenames.
    // When valueIsFullPath is true, the filenames are derived from the registry value at runtime.
    if (!targetSettings.customRegistryIsFullPath) {
        if (targetSettings.customRegistryExe.empty()) {
            errorMessage = CoreMessage(CoreMessageCode::ExeFileNameEmpty);
            return false;
        }

        if (targetSettings.customRegistryTargetFile.empty()) {
            errorMessage = CoreMessage(CoreMessageCode::TargetFileNameEmpty);
            return false;
        }
    }

    // Set registry-based mode
    params.target.useRegistry = true;

    // Copy custom registry settings
    params.target.registryKey = targetSettings.customRegistryKey;
    params.target.registryValue = targetSettings.customRegistryValue;
    params.target.valueIsFullPath = targetSettings.customRegistryIsFullPath;
    params.target.spawnFileName = targetSettings.customRegistryExe;
    params.target.targetFileName = targetSettings.customRegistryTargetFile;
    params.target.shuntCount = targetSettings.customRegistryShuntCount;
    params.target.flags = targetSettings.customRegistryFlags;

    return true;
}

bool SEMPQParamsBuilder::buildCustomPathParams(
    const SEMPQTargetSettings& targetSettings,
    SEMPQCreationParams& params,
    CoreMessage& errorMessage)
{
    // Validate required fields
    if (targetSettings.customTargetPath.empty()) {
        errorMessage = CoreMessage(CoreMessageCode::CustomTargetEmpty);
        return false;
    }

    // Set hardcoded path mode
    params.target.useRegistry = false;

    // Copy custom path settings
    params.target.programPath = targetSettings.customTargetPath;
    params.target.shuntCount = targetSettings.customTargetShuntCount;

    // Set flags
    params.target.flags = 0;
    if (targetSettings.extendedRedir) {
        params.target.flags |= MPQD_EXTENDED_REDIR;
    }
    if (targetSettings.customTargetNoSpawning) {
        params.target.flags |= MPQD_NO_SPAWNING;
    }

    return true;
}
