/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// LaunchErrors.h : What the user is told when a game can't be started or
// patched, as MPQDraft, its command line, SEMPQs and the patcher in the game all
// tell it

#ifndef LAUNCHERRORS_H
#define LAUNCHERRORS_H

#include <string>

// Each is the reason alone, in plain English. Paths are given and returned as
// they are.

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

// A program whose MPQs can't be patched because it has Storm built in (see
// BuiltInStorm.h)
std::string describeBuiltInStorm(const std::string& programPath);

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

#endif // LAUNCHERRORS_H
