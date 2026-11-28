/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PatchLimits.cpp : Checks a patch against the limits of the patching kernel

#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "core/PatchLimits.h"
#include "core/PatcherLimits.h"
#include "core/PatcherFlags.h"
#include "core/CodePageText.h"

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
		return "\"Do not inject into child processes\" (no spawning) can't be used with a shunt count. With a shunt count, the game is only patched once it has restarted itself, which it does as a child process.";

	return NULL;
}

std::string describeSystemError(unsigned long error, const std::string& systemMessage)
{
	const char* lpszSpace = " \t\r\n";
	const size_t first = systemMessage.find_first_not_of(lpszSpace);
	const std::string text = first == std::string::npos ? std::string()
		: systemMessage.substr(first, systemMessage.find_last_not_of(lpszSpace) - first + 1);

	// Windows' own codes are small numbers, and Storm's are written in hexadecimal
	char szCode[32];
	sprintf(szCode, error < 0x10000 ? "%lu" : "0x%08lX", error);

	return text.empty() ? std::string("Error ") + szCode : text + " (error " + szCode + ")";
}

std::string describeMPQLoadError(const std::string& mpqPath, unsigned long error, const std::string& systemMessage)
{
	return "An MPQ could not be loaded.\n\n" + mpqPath + "\n\n" + describeSystemError(error, systemMessage);
}

std::string describeStartError(const std::string& programPath, unsigned long error, const std::string& systemMessage)
{
	std::string message = "The program could not be started.\n\n" + programPath + "\n\n" + describeSystemError(error, systemMessage);

	// ERROR_ELEVATION_REQUIRED: the program asks for administrator rights, which whoever starts it has to have already
	if (error == 740)
		message += "\n\nThe program has to be run as administrator, so MPQDraft, or the SEMPQ, has to be run as administrator too.";
	return message;
}

std::string describe64BitProgram(const std::string& programPath)
{
	return "The program is a 64-bit program, which MPQDraft can't patch. It only works with 32-bit programs.\n\n" + programPath;
}

std::string describeInjectionError(const std::string& programPath, unsigned long error, const std::string& systemMessage)
{
	return "The program was started, but MPQDraft could not get into it to patch it, so it was closed again. Security software may have stopped MPQDraft.\n\n"
		+ programPath + "\n\n" + describeSystemError(error, systemMessage);
}

std::string describePluginLoadError(const std::string& plugin, const std::string& step, unsigned long error, const std::string& systemMessage)
{
	std::string message = "The plugin " + plugin + " could not be " + step + ".";
	if (error)
		message += "\n\n" + describeSystemError(error, systemMessage);
	return message;
}

// The file's name, without its folder. By character, as the second byte of a letter can be a backslash.
static std::string fileNameOf(const std::string& path)
{
	const size_t separator = findLastCharacterOf(path, "\\/", 0);
	return separator == std::string::npos ? path : path.substr(separator + 1);
}

std::string describeNotPatched(const std::string& programPath, const std::string& targetPath, unsigned long shuntCount,
	bool exitCodeKnown, unsigned long exitCode)
{
	char szNumber[32];
	const bool bSameProgram = _stricmp(programPath.c_str(), targetPath.c_str()) == 0;

	if (shuntCount)
	{
		sprintf(szNumber, "%lu", shuntCount);
		return "Nothing was patched. With a shunt count of " + std::string(szNumber) + ", " + fileNameOf(targetPath)
			+ " is only patched once it has been started that many times before, as a game that starts itself again is, and it wasn't."
			+ " If the game doesn't start itself again, its shunt count should be 0.";
	}

	if (!bSameProgram)
		return "Nothing was patched. " + fileNameOf(programPath) + " was started, but " + fileNameOf(targetPath)
			+ ", which the patch is for, was not started from it, or was started in a way MPQDraft can't follow.";

	std::string message = "The game ended before MPQDraft could patch it";
	if (exitCodeKnown)
	{
		sprintf(szNumber, "%lu", exitCode);
		message += std::string(", with exit code ") + szNumber;
	}
	return message + ". Security software may have removed or blocked MPQDraft's patcher.";
}

std::string gameErrorWindowText(const std::string& message)
{
	return message + "\n\nThe game will now close.";
}
