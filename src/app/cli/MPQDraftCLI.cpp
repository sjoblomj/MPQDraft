/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// MPQDraftCLI.cpp : Implementation of command-line interface for MPQDraft
//

#include <windows.h>
#include <shlwapi.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <algorithm>
#include "../../common/QDebug.h"
#include "../../common/FunctionCast.h"
#include "MPQDraftCLI.h"
#include "CommandParser.h"
#include "../../core/PluginManager.h"
#include "../../core/TextEncoding.h"
#include "../../core/GameData.h"
#include "../../core/GameDetection.h"
#include "../../core/PatcherFlags.h"
#include "../../core/PatchLimits.h"
#include "../../core/LaunchPaths.h"
#include "../../core/GameReports.h"
#include "../../core/PluginLoader.h"
#include "../../sempq/SEMPQCreator.h"
#include "../resource_ids.h"
#include "version.h"

/////////////////////////////////////////////////////////////////////////////
// Helper functions

// Helper for case-insensitive string comparison
// A new, empty folder for temporary files, which is deleted with everything in it
// when this goes out of scope. path is empty if it couldn't be made.
class TemporaryFolder
{
public:
	std::string path;

	TemporaryFolder()
	{
		char szTempDir[MAX_PATH], szName[MAX_PATH];
		if (!GetTempPathA(sizeof(szTempDir), szTempDir) || !GetTempFileNameA(szTempDir, "MQD", 0, szName))
			return;
		// GetTempFileName makes a file with a unique name, which becomes the folder
		DeleteFileA(szName);
		if (CreateDirectoryA(szName, NULL))
			path = szName;
	}

	~TemporaryFolder()
	{
		if (path.empty())
			return;
		WIN32_FIND_DATAA findData;
		HANDLE hFind = FindFirstFileA((path + "\\*").c_str(), &findData);
		if (hFind != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
					DeleteFileA((path + "\\" + findData.cFileName).c_str());
			} while (FindNextFileA(hFind, &findData));
			FindClose(hFind);
		}
		RemoveDirectoryA(path.c_str());
	}
};

static std::string toLower(const std::string& str) {
	std::string result = str;
	std::transform(result.begin(), result.end(), result.begin(), ::tolower);
	return result;
}

// Static storage for persistent game data (needed for returning pointers)
static std::vector<SupportedGame> s_persistentGames;
static bool s_gamesInitialized = false;

// Find a game component by alias (case-insensitive)
static bool findGameByAlias(const std::string& alias,
                            const SupportedGame** outGame,
                            const GameComponent** outComponent) {
	if (!s_gamesInitialized) {
		s_persistentGames = getSupportedGames();
		s_gamesInitialized = true;
	}

	std::string lowerAlias = toLower(alias);

	for (const auto& game : s_persistentGames) {
		for (const auto& comp : game.components) {
			for (const auto& compAlias : comp.aliases) {
				if (toLower(compAlias) == lowerAlias) {
					*outGame = &game;
					*outComponent = &comp;
					return true;
				}
			}
		}
	}

	return false;
}

/////////////////////////////////////////////////////////////////////////////
// CMPQDraftCLI implementation

BOOL CMPQDraftCLI::ExecutePatch(
	IN const PatchCommand& cmd,
	IN LPCSTR lpszPatcherDLLPath
)
{
	printf("MPQDraft CLI - Patch Mode\n");
	QDebugOut("MPQDraft CLI - Patch Mode");

	// Print configuration
	printf("Target executable: %s\n", cmd.target.c_str());
	// Diablo II and Warcraft III are started through a launcher, and the game itself is what's patched
	const std::string patchTarget = patchTargetForProgram(cmd.target);
	if (patchTarget != cmd.target)
		printf("Program to patch, which it starts: %s\n", patchTarget.c_str());
	if (!cmd.parameters.empty())
		printf("Parameters: %s\n", cmd.parameters.c_str());
	printf("Extended redirection: %s\n", cmd.extendedRedir ? "enabled" : "disabled");
	printf("No spawning: %s\n", cmd.noSpawning ? "enabled" : "disabled");
	printf("Shunt count: %d\n", cmd.shuntCount);

	printf("MPQ files (%d):\n", (int)cmd.mpqs.size());
	for (size_t i = 0; i < cmd.mpqs.size(); i++)
	{
		printf("  [%d] %s\n", (int)i, cmd.mpqs[i].c_str());
	}
	printf("Plugin files (%d):\n", (int)cmd.plugins.size());
	for (size_t i = 0; i < cmd.plugins.size(); i++)
	{
		printf("  [%d] %s\n", (int)i, cmd.plugins[i].c_str());
	}

	QDebugOut("Target = %s", cmd.target.c_str());
	QDebugOut("MPQs = %d", (int)cmd.mpqs.size());
	QDebugOut("Plugins = %d", (int)cmd.plugins.size());

	// Load plugin modules. The plugins stay loaded, and the files with their settings last,
	// until the game has ended. The plugins are unloaded last.
	PluginManager pluginManager;
	TemporaryFolder tempFolder;
	std::vector<MPQDRAFTPLUGINMODULE> modules;
	if (!cmd.plugins.empty())
	{
		// The last --mpq has the highest priority
		PluginManager::ReadinessInput readiness;
		readiness.targetPath = patchTarget;
		readiness.game = gameForProgram(patchTarget);
		readiness.mpqs = cmd.mpqs;
		if (!LoadPluginModules(pluginManager, cmd.plugins, cmd.pluginOptions, readiness, tempFolder.path, modules))
		{
			printf("Failed to load plugin modules\n");
			QDebugOut("Failed to load plugin modules");
			return FALSE;
		}
	}
	else
	{
		QDebugOut("No plugins specified");
	}

	// Convert MPQ paths to LPCSTR array
	std::vector<const char*> mpqPtrs;
	for (size_t i = 0; i < cmd.mpqs.size(); i++)
	{
		mpqPtrs.push_back(cmd.mpqs[i].c_str());
	}

	// Compile the flags
	const DWORD dwFlags = patchFlags(cmd);
	if ((dwFlags & MPQD_WAIT_FOR_DEBUGGER) && !modules.empty())
	{
		printf("The game will wait for a debugger before it loads the plugins. Attach one to %s, which then stops in it.\n", patchTarget.c_str());
		fflush(stdout);
	}

	// Execute the patcher
	QDebugOut("About to call ExecutePatcher with %d MPQs and %d modules", (int)mpqPtrs.size(), (int)modules.size());
	BOOL bSuccess = ExecutePatcher(
		lpszPatcherDLLPath,
		cmd.target.c_str(),
		patchTarget.c_str(),
		cmd.parameters.c_str(),
		dwFlags,
		cmd.shuntCount,
		mpqPtrs,
		modules,
		cmd.pluginLog
	);

	if (!bSuccess)
	{
		QDebugOut("MPQDraftPatcher failed");
		printf("MPQDraftPatcher failed\n");
	}

	return bSuccess;
}


BOOL CMPQDraftCLI::LoadPluginModules(
	IN PluginManager& pluginManager,
	IN const std::vector<std::string>& givenPaths,
	IN const std::vector<std::string>& pluginOptions,
	IN PluginManager::ReadinessInput readiness,
	IN const std::string& tempDir,
	OUT std::vector<MPQDRAFTPLUGINMODULE>& modules
)
{
	// As given, until they're all known and can be put in the order to load them in
	std::vector<std::string> qdpPaths = givenPaths;

	for (size_t i = 0; i < qdpPaths.size(); i++)
	{
		const std::string& pluginPath = qdpPaths[i];

		// Load the plugin
		CoreMessage errorMessage;
		if (!pluginManager.addPlugin(pluginPath, errorMessage))
		{
			printf("ERROR: Unable to load plugin: %s\n", pluginPath.c_str());
			printf("       %s\n", utf8ToAnsiLossy(errorMessage.text()).c_str());
			QDebugOut("ERROR: Unable to load plugin: <%s>", pluginPath.c_str());
			return FALSE;
		}

		const PluginInfo* pluginInfo = pluginManager.getPluginInfo(pluginPath);
		if (!pluginInfo)
		{
			printf("ERROR: Failed to get plugin info for: %s\n", pluginPath.c_str());
			QDebugOut("ERROR: Failed to get plugin info for: <%s>", pluginPath.c_str());
			return FALSE;
		}

		// Names are UTF-8. Letters the console's code page lacks become question marks.
		std::string pluginName;
		pluginName = utf8ToAnsiLossy(pluginInfo->strPluginName);

		printf("Loaded plugin: %s (ID: 0x%08X, Name: %s)\n",
			pluginPath.c_str(),
			pluginInfo->dwPluginID,
			pluginName.c_str());
		QDebugOut("Loaded plugin: <%s> (ID: 0x%08X, Name: %s)",
			pluginPath.c_str(),
			pluginInfo->dwPluginID,
			pluginName.c_str());

	}

	// A plugin is loaded after those it says it needs or comes after. Otherwise the order given is kept.
	CoreMessage orderError;
	if (!pluginManager.orderSelection(givenPaths, qdpPaths, orderError))
	{
		std::string text;
		text = utf8ToAnsiLossy(orderError.text());
		printf("ERROR: %s\n", text.c_str());
		QDebugOut("ERROR: %s", text.c_str());
		return FALSE;
	}

	// Plugins for other games, or that refuse the program, can't be used. A SEMPQ's
	// players may have another version of the game, so only the games are checked then.
	const std::string program = readiness.forSEMPQ ? std::string() : readiness.targetPath;
	bool bAllCompatible = true;
	for (const std::string& pluginPath : qdpPaths)
	{
		const PluginManager::Compatibility compatibility = pluginManager.checkCompatibility(pluginPath, readiness.game, program, true);
		if (compatibility.compatible)
			continue;

		std::string pluginName, games;
		pluginName = utf8ToAnsiLossy(pluginManager.getPluginInfo(pluginPath)->strPluginName);
		for (const std::string& game : compatibility.otherGames)
			games += (games.empty() ? "" : ", ") + game;
		if (compatibility.refusesProgram)
			printf("ERROR: Plugin '%s' can't be used with %s.\n", pluginName.c_str(), program.c_str());
		else
			printf("ERROR: Plugin '%s' is only for %s.\n", pluginName.c_str(), games.c_str());
		QDebugOut("ERROR: Plugin '%s' isn't compatible", pluginName.c_str());
		bAllCompatible = false;
	}
	if (!bAllCompatible)
		return FALSE;

	// The plugins' settings, which the plugins are checked with
	CoreMessage optionError;
	if (!pluginManager.assignSettingOptions(qdpPaths, pluginOptions, readiness.settings, optionError))
	{
		std::string text;
		text = utf8ToAnsiLossy(optionError.text());
		printf("ERROR: %s\n", text.c_str());
		QDebugOut("ERROR: %s", text.c_str());
		return FALSE;
	}

	// Ask the plugins whether they're ready, all at once, so every problem is shown
	readiness.noUI = true;
	readiness.plugins = qdpPaths;
	std::vector<PluginManager::ReadinessMessage> messages;
	const bool ready = pluginManager.checkReadiness(readiness, messages);
	for (const PluginManager::ReadinessMessage& message : messages)
	{
		// Letters the console's code page lacks become question marks
		std::string pluginName, text;
		pluginName = utf8ToAnsiLossy(message.pluginName);
		text = utf8ToAnsiLossy(message.text.text());
		printf("%s: Plugin '%s': %s\n", message.error ? "ERROR" : "WARNING", pluginName.c_str(), text.c_str());
		QDebugOut("%s: Plugin '%s': %s", message.error ? "ERROR" : "WARNING", pluginName.c_str(), text.c_str());
	}
	if (!ready)
	{
		printf("       The plugins aren't ready. Their settings can be given with --plugin-option, and old-style plugins can be set up in the GUI version of MPQDraft.\n");
		return FALSE;
	}

	// Get all modules for each plugin (plugin DLL + any auxiliary modules), and those carrying its settings
	for (const std::string& pluginPath : qdpPaths)
	{
		std::vector<MPQDRAFTPLUGINMODULE> pluginModules;
		CoreMessage settingsError;
		if (!pluginManager.getPluginModules(pluginPath, pluginModules, settingsError)
			|| !pluginManager.getSettingModules(pluginPath, readiness.settings[pluginPath], tempDir, pluginModules, settingsError))
		{
			std::string text, pluginName;
			text = utf8ToAnsiLossy(settingsError.text());
			pluginName = utf8ToAnsiLossy(pluginManager.getPluginInfo(pluginPath)->strPluginName);
			printf("ERROR: Plugin '%s': %s\n", pluginName.c_str(), text.c_str());
			QDebugOut("ERROR: %s", text.c_str());
			return FALSE;
		}
		modules.insert(modules.end(), pluginModules.begin(), pluginModules.end());
	}

	PluginManager::ValidationResult validation = pluginManager.validateSelection(qdpPaths);
	if (!validation.valid)
	{
		printf("ERROR: %s\n", utf8ToAnsiLossy(validation.errorMessage.text()).c_str());
		QDebugOut("ERROR: %s", validation.errorMessage.text().c_str());
		return FALSE;
	}

	return TRUE;
}

BOOL CMPQDraftCLI::ExecutePatcher(
	IN LPCSTR lpszPatcherDLLPath,
	IN LPCSTR lpszProgramPath,
	IN LPCSTR lpszTargetPath,
	IN LPCSTR lpszParameters,
	IN DWORD dwFlags,
	IN int shuntCount,
	IN const std::vector<const char*>& mpqs,
	IN const std::vector<MPQDRAFTPLUGINMODULE>& modules,
	IN const std::string& pluginLog
)
{
	if (!lpszPatcherDLLPath || !lpszProgramPath || !lpszParameters)
		return FALSE;

	// Load the patcher DLL, and free it on the way out, as Windows won't delete it while it's loaded
	HMODULE hDLL = LoadLibrary(lpszPatcherDLLPath);
	if (!hDLL)
	{
		printf("Failed to load patcher DLL: %s\n", lpszPatcherDLLPath);
		QDebugOut("Failed to load patcher DLL: %s", lpszPatcherDLLPath);
		return FALSE;
	}
	struct LibraryRelease
	{
		HMODULE hModule;
		~LibraryRelease() { FreeLibrary(hModule); }
	} releaseDLL = { hDLL };

	// Get the patcher function
	MPQDraftPatcherPtr MPQDraftPatcher = FunctionCast<MPQDraftPatcherPtr>(GetProcAddress(hDLL, "MPQDraftPatcher"));
	if (!MPQDraftPatcher)
	{
		printf("Failed to get MPQDraftPatcher function\n");
		QDebugOut("Failed to get MPQDraftPatcher function");
		return FALSE;
	}

	const char* lpszPathError = checkPatchPaths(lpszProgramPath, (DWORD)mpqs.size(), mpqs.data());
	if (lpszPathError)
	{
		printf("%s\n", lpszPathError);
		QDebugOut("%s", lpszPathError);
		return FALSE;
	}

	char szCurDir[MAX_PATH + 1];

	// Get the startup directory (directory of the target program)
	const std::string startDir = parentDirectory(lpszProgramPath);

	// Get the current directory (directory of MPQDraft)
	GetModuleFileName(NULL, szCurDir, MAX_PATH);
	PathRemoveFileSpec(szCurDir);

	// Build the command line from the program and parameters
	std::string commandLine = buildCommandLine(lpszProgramPath, lpszParameters);

	// Use the same environment as for MPQDraft
	STARTUPINFO si;
	GetStartupInfo(&si);

	// What the plugins report in the game is printed once it has ended
	const std::string reportFile = startCollectingGameReports(hDLL);
	// The plugins are loaded here already, and prepare the game with the host they have
	SharePluginHost(hDLL);

	// Execute the patcher
	BOOL bPatchSuccess = MPQDraftPatcher(
		lpszProgramPath,           // Application name
		&commandLine[0],           // Command line
		NULL,                      // Process attributes
		NULL,                      // Thread attributes
		FALSE,                     // Inherit handles
		0,                         // Creation flags
		NULL,                      // Environment
		startDir.c_str(),          // Current directory
		&si,                       // Startup info
		dwFlags,                   // Patching flags
		szCurDir,                  // MPQDraft directory
		lpszTargetPath,            // The program to patch, which the one started may start in turn
		(DWORD)shuntCount,         // Shunt count
		(DWORD)mpqs.size(),        // Number of MPQs
		(DWORD)modules.size(),     // Number of modules
		mpqs.empty() ? NULL : const_cast<LPCSTR*>(&mpqs[0]),  // MPQ array
		modules.empty() ? NULL : const_cast<MPQDRAFTPLUGINMODULE*>(&modules[0])  // Module array
	);

	// Every report, as the command line is also how plugins are tested
	const std::vector<GameReport> reports = finishCollectingGameReports(hDLL, reportFile);
	for (size_t i = 0; i < reports.size(); i++)
	{
		// Reports are UTF-8
		printf("%s\n", utf8ToAnsiLossy(formatGameReportLine(reports[i])).c_str());
	}

	// The same lines, kept for a plugin's author to read afterwards
	if (!pluginLog.empty())
	{
		if (writeGameReportLog(pluginLog, reports))
			printf("What the plugins reported was written to %s\n", pluginLog.c_str());
		else
			printf("ERROR: What the plugins reported could not be written to %s\n", pluginLog.c_str());
	}

	return bPatchSuccess;
}

/////////////////////////////////////////////////////////////////////////////
// ExecuteSEMPQ - Create a Self-Executing MPQ

BOOL CMPQDraftCLI::ExecuteSEMPQ(IN const SEMPQCommand& cmd)
{
	printf("MPQDraft CLI - SEMPQ Creation Mode\n");
	QDebugOut("MPQDraft CLI - SEMPQ Creation Mode");

	// Print configuration
	printf("Output: %s\n", cmd.outputPath.c_str());
	printf("Name: %s\n", cmd.sempqName.c_str());
	printf("MPQ: %s\n", cmd.mpqPath.c_str());

	switch (cmd.mode)
	{
		case SEMPQTargetMode::SupportedGame:
			printf("Mode: Supported Game\n");
			printf("  Game alias: %s\n", cmd.gameName.c_str());
			break;

		case SEMPQTargetMode::CustomRegistry:
			printf("Mode: Custom Registry\n");
			printf("  Registry Key: %s\n", cmd.registryKey.c_str());
			printf("  Registry Value: %s\n", cmd.registryValue.c_str());
			printf("  Full Path: %s\n", cmd.fullPath ? "yes" : "no");
			if (!cmd.fullPath)
			{
				printf("  Exe File: %s\n", cmd.exeFileName.c_str());
				printf("  Target File: %s\n", cmd.targetFileName.c_str());
			}
			break;

		case SEMPQTargetMode::CustomTarget:
			printf("Mode: Custom Target\n");
			printf("  Target: %s\n", cmd.targetPath.c_str());
			break;
	}

	if (!cmd.parameters.empty())
		printf("Parameters: %s\n", cmd.parameters.c_str());
	printf("Extended redirection: %s\n", cmd.extendedRedir ? "enabled" : "disabled");
	printf("No spawning: %s\n", cmd.noSpawning ? "enabled" : "disabled");
	printf("Shunt count: %d\n", cmd.shuntCount);
	if (!cmd.iconPath.empty())
		printf("Icon: %s\n", cmd.iconPath.c_str());

	printf("Plugin files (%d):\n", (int)cmd.plugins.size());
	for (size_t i = 0; i < cmd.plugins.size(); i++)
	{
		printf("  [%d] %s\n", (int)i, cmd.plugins[i].c_str());
	}

	// Nobody can be asked here whether to replace a file. A SEMPQ is replaced, as when a mod's is made again, but any other file is most likely a mistake.
	if (!cmd.overwrite && GetFileAttributesA(cmd.outputPath.c_str()) != INVALID_FILE_ATTRIBUTES && !isSEMPQFile(cmd.outputPath))
	{
		printf("ERROR: The output file already exists, and isn't a SEMPQ: %s\nUse --overwrite to replace it.\n", cmd.outputPath.c_str());
		QDebugOut("The output file already exists, and isn't a SEMPQ");
		return FALSE;
	}

	// Build SEMPQCreationParams
	SEMPQCreationParams params;
	params.outputPath = cmd.outputPath;
	params.sempqName  = cmd.sempqName;
	params.mpqPath    = cmd.mpqPath;
	params.iconPath   = cmd.iconPath;
	params.parameters = cmd.parameters;
	params.shuntCount = cmd.shuntCount;

	// Build flags
	params.flags = sempqFlags(cmd);

	// Set up target based on mode
	switch (cmd.mode)
	{
		case SEMPQTargetMode::SupportedGame:
		{
			// Find the game by alias
			const SupportedGame* game = nullptr;
			const GameComponent* comp = nullptr;

			if (!findGameByAlias(cmd.gameName, &game, &comp))
			{
				printf("ERROR: Game alias '%s' not found\n", cmd.gameName.c_str());
				return FALSE;
			}

			params.useRegistry = true;
			params.registryKey = game->registryKey;
			params.registryValue = game->registryValue;
			params.valueIsFullPath = false;
			params.spawnFileName = comp->fileName;
			params.targetFileName = comp->targetFileName;
			break;
		}

		case SEMPQTargetMode::CustomRegistry:
			params.useRegistry = true;
			params.registryKey = cmd.registryKey;
			params.registryValue = cmd.registryValue;
			params.valueIsFullPath = cmd.fullPath;
			params.spawnFileName = cmd.exeFileName;
			params.targetFileName = cmd.targetFileName;
			break;

		case SEMPQTargetMode::CustomTarget:
			params.useRegistry = false;
			params.targetPath = cmd.targetPath;
			// Diablo II and Warcraft III are started through a launcher, and the game itself is what's patched
			params.targetFileName = launchedGameFileName(cmd.targetPath);
			break;
	}

	// Load plugins. They stay loaded, and the files with their settings last, until the SEMPQ is made.
	PluginManager pluginManager;
	TemporaryFolder tempFolder;
	if (!cmd.plugins.empty())
	{
		// The plugins are told about the game as installed here, if it is
		PluginManager::ReadinessInput readiness;
		readiness.forSEMPQ = true;
		if (!cmd.mpqPath.empty())
			readiness.mpqs = {cmd.mpqPath};
		const SupportedGame* game = nullptr;
		const GameComponent* comp = nullptr;
		if (cmd.mode == SEMPQTargetMode::SupportedGame && findGameByAlias(cmd.gameName, &game, &comp))
		{
			readiness.game = comp->aliases.empty() ? std::string() : comp->aliases[0];
			utf8ToAnsi(locateComponent(game->registryKey, game->registryValue, comp->targetFileName), readiness.targetPath);
		}
		else if (cmd.mode == SEMPQTargetMode::CustomTarget)
		{
			readiness.targetPath = patchTargetForProgram(cmd.targetPath);
			readiness.game = gameForProgram(readiness.targetPath);
		}
		else
			readiness.game = gameForProgram(cmd.targetFileName);

		if (!LoadPluginModules(pluginManager, cmd.plugins, cmd.pluginOptions, readiness, tempFolder.path, params.pluginModules))
		{
			printf("Failed to load plugin modules\n");
			QDebugOut("Failed to load plugin modules");
			return FALSE;
		}
	}

	// Progress callback
	auto progressCallback = [](int progress, const std::string& status) {
		printf("[%3d%%] %s", progress, status.c_str());
	};

	// Cancellation check (always return false - no cancellation in CLI)
	auto cancellationCheck = []() { return false; };

	// Create the SEMPQ
	SEMPQCreator creator;
	CoreMessage errorMessage;

	printf("\nCreating SEMPQ...\n");
	bool success = creator.createSEMPQ(params, progressCallback, cancellationCheck, errorMessage);

	if (!success)
	{
		const std::string text = utf8ToAnsiLossy(errorMessage.text());
		printf("\nERROR: Failed to create SEMPQ: %s\n", text.c_str());
		QDebugOut("Failed to create SEMPQ: %s", text.c_str());
		return FALSE;
	}

	printf("\nSEMPQ created successfully: %s\n", cmd.outputPath.c_str());
	return TRUE;
}
