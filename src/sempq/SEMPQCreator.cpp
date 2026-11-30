/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// SEMPQCreator.cpp - What making SEMPQs does the same on every system. The
// rest is in SEMPQCreator_win.cpp, and SEMPQCreator_other.cpp elsewhere.

#include "sempq/SEMPQCreator.h"
#include "sempq/SEMPQData.h"
#include "sempq/IconFile.h"
#include "core/CodePageText.h"
#include "core/LaunchPaths.h"
#include "core/MPQDraftPlugin.h"
#include "core/PatchLimits.h"
#include "core/TextEncoding.h"
#include <cctype>
#include <cstdio>

// The program's file name, after its folder
static std::string programFileName(const std::string& path)
{
	const size_t separator = findLastCharacterOf(path, "\\/", 0);
	return separator == std::string::npos ? path : path.substr(separator + 1);
}

// Whether two paths are written the same but for the case of ASCII letters, as Windows takes file names
static bool sameIgnoringCase(const char* lpszFirst, const char* lpszSecond)
{
	for (; *lpszFirst && *lpszSecond; lpszFirst++, lpszSecond++)
	{
		if (std::tolower((unsigned char)*lpszFirst) != std::tolower((unsigned char)*lpszSecond))
			return false;
	}
	return *lpszFirst == *lpszSecond;
}

size_t sempqTextRoom()
{
	return SEMPQ_STRINGS_ROOM;
}

// The target's part of the stub's settings
static void putTarget(const PatchTarget& target, StubSettings& settings)
{
	settings.useRegistry = target.useRegistry;
	settings.parameters = target.parameters;
	settings.shuntCount = target.shuntCount;
	settings.flags = target.flags;
	if (target.useRegistry)
	{
		settings.registryKey = target.registryKey;
		settings.registryValue = target.registryValue;
		settings.valueIsFileName = target.valueIsFullPath;
		settings.targetFileName = target.targetFileName;
		settings.spawnFileName = target.spawnFileName;
		return;
	}

	// The program to patch is the one started, unless that's a launcher, which starts the game beside it
	settings.targetFolder = parentDirectory(target.programPath);
	settings.spawnFileName = programFileName(target.programPath);
	settings.targetFileName = target.targetFileName.empty() ? settings.spawnFileName : target.targetFileName;
}

size_t sempqTextSize(const PatchTarget& target)
{
	StubSettings settings;
	putTarget(target, settings);
	return stubTextSize(settings);
}

StubSettings stubSettingsFor(const SEMPQCreationParams& params, uint32_t stamp)
{
	StubSettings settings;
	settings.stamp = stamp;
	settings.name = cutSEMPQName(params.sempqName);
	settings.hasMPQ = !params.mpqPath.empty();
	putTarget(params.target, settings);
	return settings;
}

bool checkSEMPQParams(const SEMPQCreationParams& params, CoreMessage& errorMessage)
{
	if (params.outputPath.empty())
	{
		errorMessage = CoreMessage(CoreMessageCode::OutputPathEmpty);
		return false;
	}

	if (params.sempqName.empty())
	{
		errorMessage = CoreMessage(CoreMessageCode::SEMPQNameEmpty);
		return false;
	}

	for (const std::string* path : {&params.outputPath, &params.mpqPath, &params.iconPath, &params.target.programPath})
	{
		if (!isPathShortEnough(*path))
		{
			errorMessage = CoreMessage(CoreMessageCode::PathTooLong, {ansiToUtf8(*path)});
			return false;
		}
	}

	// Its text is in English only, as IconFile's
	std::string iconError;
	if (!params.iconPath.empty() && !validateIconFile(params.iconPath, iconError))
	{
		errorMessage = CoreMessage::plain(iconError);
		return false;
	}

	const char* limitError = checkPatchLimits(params.mpqPath.empty() ? 0 : 1, (DWORD)params.pluginModules.size(), params.pluginModules.data());
	if (!limitError)
		limitError = checkPatchFlags(params.target.flags, params.target.shuntCount);
	if (limitError)
	{
		errorMessage = CoreMessage::plain(limitError);
		return false;
	}

	// The stub unpacks each file by its plugin's number and its own, so of two with the same numbers, the second would get the first one's contents
	for (size_t iModule = 0; iModule < params.pluginModules.size(); iModule++)
	{
		const MPQDRAFTPLUGINMODULE& module = params.pluginModules[iModule];
		for (size_t iEarlier = 0; iEarlier < iModule; iEarlier++)
		{
			const MPQDRAFTPLUGINMODULE& earlier = params.pluginModules[iEarlier];
			// The same file twice is no harm
			if (earlier.dwComponentID == module.dwComponentID && earlier.dwModuleID == module.dwModuleID
				&& !sameIgnoringCase(earlier.szModuleFileName, module.szModuleFileName))
			{
				char szPlugin[16];
				snprintf(szPlugin, sizeof(szPlugin), "0x%08lX", (unsigned long)module.dwComponentID);
				errorMessage = CoreMessage(CoreMessageCode::PluginFilesSameNumbers, {szPlugin, std::to_string((unsigned long)module.dwModuleID),
					ansiToUtf8(earlier.szModuleFileName), ansiToUtf8(module.szModuleFileName)});
				return false;
			}
		}
	}

	// The program is found through the registry, or by its path, and not both
	const bool usesRegistry = params.target.useRegistry, hasPath = !params.target.programPath.empty();
	if (!usesRegistry && !hasPath)
	{
		errorMessage = CoreMessage(CoreMessageCode::NoTarget);
		return false;
	}
	if (usesRegistry && hasPath)
	{
		errorMessage = CoreMessage(CoreMessageCode::BothTargets);
		return false;
	}
	// The file names are added to the folder in the registry. When the registry has the program itself, there are none.
	if (usesRegistry && !params.target.valueIsFullPath && (params.target.targetFileName.empty() || params.target.spawnFileName.empty()))
	{
		errorMessage = CoreMessage(CoreMessageCode::RegistryFileNamesMissing);
		return false;
	}
	if (hasPath && programFileName(params.target.programPath).empty())
	{
		errorMessage = CoreMessage(CoreMessageCode::TargetWithoutFileName);
		return false;
	}

	// Long parameters, or a long target or registry entry, can take more room than the stub has. In English, as MPQDraft's other limits.
	const size_t textSize = sempqTextSize(params.target);
	if (textSize > SEMPQ_STRINGS_ROOM)
	{
		errorMessage = CoreMessage::plain("The SEMPQ's parameters, target and registry entry are too long: together they take "
			+ std::to_string(textSize) + " bytes, and a SEMPQ has room for " + std::to_string(SEMPQ_STRINGS_ROOM) + ".");
		return false;
	}

	// A SEMPQ is a program, and Windows only runs it as one if its name says so
	if (!hasExeExtension(params.outputPath))
	{
		errorMessage = CoreMessage(CoreMessageCode::OutputNotExe, {ansiToUtf8(params.outputPath)});
		return false;
	}

	return checkSEMPQFiles(params, errorMessage);
}

std::string cutSEMPQName(const std::string& name, unsigned int codePage)
{
	const size_t maxBytes = STUB_NAME_SIZE - 1;
	const unsigned int cp = codePage ? codePage : systemCodePage();

	// Step a whole character at a time, and stop before one that doesn't fit
	size_t end = 0;
	while (end < name.size())
	{
		const unsigned char c = (unsigned char)name[end];
		size_t charSize = 1;
		if (cp == CODE_PAGE_UTF8)
			charSize = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
		else if (isLeadByteIn(cp, (char)c))
			charSize = 2;

		if (end + charSize > maxBytes)
			break;
		end += charSize;
	}

	return name.substr(0, end);
}
