/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PatchLimits.cpp : Checks a patch against the limits of the patching kernel

#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "PatchLimits.h"
#include "../dll/PatcherLimits.h"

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

std::string describeMPQLoadError(const std::string& mpqPath, unsigned long error, const std::string& systemMessage)
{
	const char* lpszSpace = " \t\r\n";
	const size_t first = systemMessage.find_first_not_of(lpszSpace);
	const std::string text = first == std::string::npos ? std::string()
		: systemMessage.substr(first, systemMessage.find_last_not_of(lpszSpace) - first + 1);

	// Windows' own codes are small numbers, and Storm's are written in hexadecimal
	char szCode[32];
	sprintf(szCode, error < 0x10000 ? "%lu" : "0x%08lX", error);

	return "MPQDraft has encountered a fatal error: an MPQ could not be loaded.\n\n" + mpqPath + "\n\n"
		+ (text.empty() ? std::string("Error ") + szCode : text + " (error " + szCode + ")")
		+ "\n\nThe game will now close.";
}
