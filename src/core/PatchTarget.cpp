/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "core/PatchTarget.h"
#include "core/GameData.h"
#include "core/GameDetection.h"
#include "core/LaunchPaths.h"
#include "core/PatcherFlags.h"

PatchTarget patchTargetForComponent(const SupportedGame& game, const GameComponent& component)
{
	PatchTarget target;
	target.useRegistry = true;
	target.registryKey = game.registryKey;
	target.registryValue = game.registryValue;
	// Supported games always have their folder there
	target.valueIsFullPath = false;
	target.spawnFileName = component.fileName;
	target.targetFileName = component.targetFileName;
	target.shuntCount = component.shuntCount;
	target.flags = component.flags | (component.extendedRedir ? MPQD_EXTENDED_REDIR : 0);
	return target;
}

PatchTarget patchTargetForPath(const std::string& programPath)
{
	PatchTarget target;
	target.programPath = programPath;
	target.targetFileName = launchedGameFileName(programPath);
	return target;
}

PatchTarget sempqTargetForPath(const std::string& programPath)
{
	PatchTarget target;
	target.programPath = programPath;
	target.targetFileName = launcherGameFileName(programPath);
	return target;
}

std::string targetProgramPath(const PatchTarget& target)
{
	if (target.targetFileName.empty())
		return target.programPath;
	// The program's folder as patchTargetForProgram takes it, so the two give the same path
	const size_t separator = target.programPath.find_last_of("\\/");
	return target.programPath.substr(0, separator == std::string::npos ? 0 : separator + 1) + target.targetFileName;
}
