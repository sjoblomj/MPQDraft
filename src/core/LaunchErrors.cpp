/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// LaunchErrors.cpp : What the user is told when a game can't be started or patched

#include <stdio.h>
#include <string.h>
#include "core/LaunchErrors.h"
#include "core/CodePageText.h"
#include "core/PathText.h"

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

std::string describeBuiltInStorm(const std::string& programPath)
{
	return "This version of the game can't be patched with MPQs, so it wasn't started. It has Storm, the library that reads MPQs, built into its program, and MPQDraft can only use Storm as a DLL of its own (Storm.dll)."
		" Diablo II is like this from version 1.14. An earlier version of the game may work.\n\n" + programPath;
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

std::string describeNotPatched(const std::string& programPath, const std::string& targetPath, unsigned long shuntCount,
	bool exitCodeKnown, unsigned long exitCode)
{
	char szNumber[32];
	const bool bSameProgram = equalsIgnoringCase(programPath.c_str(), targetPath.c_str(), 0);

	if (shuntCount)
	{
		sprintf(szNumber, "%lu", shuntCount);
		return "Nothing was patched. With a shunt count of " + std::string(szNumber) + ", " + fileNameOf(targetPath, 0)
			+ " is only patched once it has been started that many times before, as a game that starts itself again is, and it wasn't."
			+ " If the game doesn't start itself again, its shunt count should be 0.";
	}

	if (!bSameProgram)
		return "Nothing was patched. " + fileNameOf(programPath, 0) + " was started, but " + fileNameOf(targetPath, 0)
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
