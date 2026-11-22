/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// MPQDraftCLI.h : Command-line interface for MPQDraft
//

#if !defined(MPQDRAFTCLI_H__INCLUDED_)
#define MPQDRAFTCLI_H__INCLUDED_

#pragma once

#include <windows.h>
#include <vector>
#include "../../core/PluginManager.h"
#include <string>
#include "../../core/PatcherApi.h"
#include "CommandParser.h"

/////////////////////////////////////////////////////////////////////////////
/*	CMPQDraftCLI
	Handles command-line interface operations for MPQDraft. This class
	encapsulates all CLI-specific functionality, including argument parsing,
	MPQ/plugin loading, and launching the patched executable. */

class CMPQDraftCLI
{
public:
	// Execute patch command - patch and launch a game
	BOOL ExecutePatch(
		IN const PatchCommand& cmd,
		IN LPCSTR lpszPatcherDLLPath
	);

	// Execute SEMPQ command - create a Self-Executing MPQ
	BOOL ExecuteSEMPQ(
		IN const SEMPQCommand& cmd
	);

private:
	// Load plugin modules from file paths, after checking that the plugins are
	// ready for what's described in readiness, which this fills in the plugins
	// and settings of. The settings are given as on the command line. Files
	// carrying them into the game are written to tempDir.
	// The plugins are loaded into pluginManager, which must keep them loaded
	// until the game has ended, or the SEMPQ is made, as plugins are promised.
	BOOL LoadPluginModules(
		IN PluginManager& pluginManager,
		IN const std::vector<std::string>& qdpPaths,
		IN const std::vector<std::string>& pluginOptions,
		IN PluginManager::ReadinessInput readiness,
		IN const std::string& tempDir,
		OUT std::vector<MPQDRAFTPLUGINMODULE>& modules
	);

	// Execute the patcher with the given parameters
	BOOL ExecutePatcher(
		IN LPCSTR lpszPatcherDLLPath,
		IN LPCSTR lpszProgramPath,
		IN LPCSTR lpszTargetPath,
		IN LPCSTR lpszParameters,
		IN DWORD dwFlags,
		IN int shuntCount,
		IN const std::vector<const char*>& mpqs,
		IN const std::vector<MPQDRAFTPLUGINMODULE>& modules,
		IN const std::string& pluginLog
	);
};

#endif // !defined(MPQDRAFTCLI_H__INCLUDED_)
