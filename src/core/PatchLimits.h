/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PatchLimits.h : Checks a patch against the limits of the patching kernel

#ifndef PATCHLIMITS_H
#define PATCHLIMITS_H

#include <string>
#include "core/MPQDraftPlugin.h"
#include "core/PatcherApi.h"

// Returns NULL if the request is one this patcher can use, of its own size,
// with every pointer the patcher needs, and every path and text short enough,
// and otherwise a description of the problem. The MPQ names and the modules are
// only needed when their counts aren't 0. The language isn't checked here, as
// that takes PluginLoader. The other checks below assume this one passed.
const char* checkPatchRequest(const MPQDRAFTPATCHREQUEST* lpRequest);

// Returns NULL if the patch fits the fixed-size arrays that the patching kernel
// uses in the game process, and otherwise a description of the problem.
//
// Only modules to execute count as plugins. A SEMPQ passes every file embedded
// in it, including the patcher DLL, so the total number of modules isn't limited
// here.
const char* checkPatchLimits(DWORD nPatchMPQs, DWORD nModules, const MPQDRAFTPLUGINMODULE* lpModules);

// Returns NULL if the paths fit the patching kernel's buffers, and otherwise a
// description of the problem. A path that doesn't fit would be cut short, and so
// name a different file.
const char* checkPatchPaths(LPCSTR lpszTargetPath, DWORD nPatchMPQs, const LPCSTR* lplpszMPQNames);

// Returns NULL if the flags and the shunt count can be used together, and
// otherwise a description of the problem. With a shunt count, the game is only
// patched once it has restarted itself, as a process of its own, and with
// MPQD_NO_SPAWNING the patcher doesn't follow the game into the processes it
// starts, so the two together would patch nothing.
const char* checkPatchFlags(DWORD dwFlags, DWORD nShuntCount);

// What the user is told when the patch fails. Each is the reason alone, as it's
// shown once the game has ended by whoever started it. Paths are given and
// returned as they are, and the texts are otherwise plain English.

// An error as Windows describes it, with its code: "<text> (error <code>)", or
// "Error <code>" if Windows has no text for it. The text is trimmed, as Windows
// ends its own with a line break. Codes that aren't Windows' own, such as
// Storm's, are written in hexadecimal.
std::string describeSystemError(unsigned long error, const std::string& systemMessage);

// A patch MPQ that can't be loaded: the MPQ, by its path, and the error
std::string describeMPQLoadError(const std::string& mpqPath, unsigned long error, const std::string& systemMessage);

// The program that couldn't be started, and the error. If it needs
// administrator rights, says what to do about it.
std::string describeStartError(const std::string& programPath, unsigned long error, const std::string& systemMessage);

// A program that can't be patched because it's a 64-bit one
std::string describe64BitProgram(const std::string& programPath);

// A program that was started, but that MPQDraft's patcher couldn't be put in
std::string describeInjectionError(const std::string& programPath, unsigned long error, const std::string& systemMessage);

// A plugin, by its name or file, that couldn't be loaded in the game: step says
// what was being done, such as "loaded" or "started"
std::string describePluginLoadError(const std::string& plugin, const std::string& step, unsigned long error, const std::string& systemMessage);

// Why nothing was patched, when the game was started, has ended, and nothing
// was reported: the program to patch was never started, by the program that
// was, or as many times as the shunt count says, or it ended before the patcher
// got anywhere. The exit code is that of the program started, if it's known.
std::string describeNotPatched(const std::string& programPath, const std::string& targetPath, unsigned long shuntCount,
	bool exitCodeKnown, unsigned long exitCode);

// What's added to an error shown in the game itself, in a window, when nothing
// collects the reports
std::string gameErrorWindowText(const std::string& message);

#endif // PATCHLIMITS_H
