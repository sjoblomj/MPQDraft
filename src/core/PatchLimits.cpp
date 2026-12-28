/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PatchLimits.cpp : Checks a patch against the limits of the patching kernel

#include <string.h>
#include <stdio.h>
#include "core/PatchLimits.h"
#include "core/PatcherLimits.h"
#include "core/PatcherFlags.h"

const char* checkPatchRequest(const MPQDRAFTPATCHREQUEST* lpRequest)
{
	if (!lpRequest)
		return "Nothing was given to patch.";
	// The DLL always comes with the program that asks it, so another size is a mistake
	if (lpRequest->cbSize != sizeof(MPQDRAFTPATCHREQUEST))
		return "The patch was asked for by another version of MPQDraft than its patcher's.";
	if (!lpRequest->lpszProgramPath || !lpRequest->lpszProgramPath[0])
		return "No program to start was given.";

	if (lpRequest->nMPQs && !lpRequest->lplpszMPQs)
		return "No list of MPQs was given.";
	for (DWORD iMPQ = 0; iMPQ < lpRequest->nMPQs; iMPQ++)
	{
		if (!lpRequest->lplpszMPQs[iMPQ])
			return "An MPQ was given without a path.";
	}

	if (lpRequest->nModules && !lpRequest->lpModules)
		return "No list of plugin files was given.";

	// They go into the patch context's fixed-size buffers
	if (lpRequest->lpszStartFolder && strlen(lpRequest->lpszStartFolder) >= MAX_PATH)
		return "The path of the folder to start the program in is too long.";
	if (lpRequest->lpszReportFile && strlen(lpRequest->lpszReportFile) >= MPQDRAFT_MAX_PATH)
		return "The path of the file for the game's reports is too long.";
	// Room is left for the log's own name
	if (lpRequest->lpszDebugLogFolder && strlen(lpRequest->lpszDebugLogFolder) >= MAX_PATH - 64)
		return "The path of the folder for the debug log is too long.";
	if (lpRequest->lpszLanguage && strlen(lpRequest->lpszLanguage) >= 16)
		return "The language given is too long.";

	return NULL;
}

const char* checkPatchLimits(DWORD nPatchMPQs, DWORD nModules, const MPQDRAFTPLUGINMODULE* lpModules)
{
	if (nPatchMPQs > MAX_PATCH_MPQS)
		return "Too many MPQs.";

	DWORD nPlugins = 0;
	for (DWORD iModule = 0; iModule < nModules; iModule++)
	{
		if (lpModules[iModule].bExecute)
			nPlugins++;
	}

	if (nPlugins > MAX_MPQDRAFT_PLUGINS)
		return "Too many plugins.";

	return NULL;
}

const char* checkPatchPaths(LPCSTR lpszTargetPath, DWORD nPatchMPQs, const LPCSTR* lplpszMPQNames)
{
	if (strlen(lpszTargetPath) >= MAX_PATH)
		return "The path of the target is too long.";

	for (DWORD iMPQ = 0; iMPQ < nPatchMPQs; iMPQ++)
	{
		if (strlen(lplpszMPQNames[iMPQ]) >= MAX_PATH)
			return "The path of an MPQ is too long.";
	}

	return NULL;
}

const char* checkPatchFlags(DWORD dwFlags, DWORD nShuntCount)
{
	if ((dwFlags & MPQD_NO_SPAWNING) && nShuntCount)
		return "\"Do not inject into child processes\" (no spawning) can't be used with a shunt count. With that option, the game is patched as soon as it starts, and again if it restarts itself, so the shunt count should be 0.";

	return NULL;
}
