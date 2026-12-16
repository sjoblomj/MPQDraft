/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#pragma once
#include <vector>
#include <string>
#include "core/PatchTarget.h"
#include "sempq/SEMPQParamsBuilder.h"

enum class CommandType {
	None,           // Help or the version was asked for, or it's an error
	Patch,
	SEMPQ,
	ListGames
};

// Parsed command line data for patch command
struct PatchCommand {
	std::string target;
	std::string parameters;
	std::vector<std::string> mpqs;
	std::vector<std::string> plugins;
	std::vector<std::string> pluginOptions;  // "name=value" or "id:name=value", in UTF-8
	bool extendedRedir = true;          // MPQD_EXTENDED_REDIR
	bool noSpawning = false;            // MPQD_NO_SPAWNING
	bool waitForDebugger = false;       // MPQD_WAIT_FOR_DEBUGGER
	std::string pluginLog;              // The file to keep what the plugins report in, or empty
	int shuntCount = 0;
};

// The patching flags a patch command asks for, as the patcher takes them; see PatcherFlags.h
unsigned long patchFlags(const PatchCommand& cmd);

struct SEMPQCommand {
	SEMPQTargetMode mode = SEMPQTargetMode::SupportedGame;

	std::string outputPath;
	bool overwrite = false;             // Replace the output file even if it isn't a SEMPQ
	std::string sempqName;

	// For a supported game
	std::string gameName;               // An alias, such as "starcraft"

	// For a program found through a registry entry
	std::string registryKey;
	std::string registryValue;
	std::string exeFileName;            // The program to start
	std::string targetFileName;         // The program to patch
	bool fullPath = false;              // Whether the value is the program, rather than its folder

	// For a program by its path
	std::string targetPath;

	// For any of them
	std::string mpqPath;
	std::vector<std::string> plugins;
	std::vector<std::string> pluginOptions;  // As PatchCommand's
	std::string parameters;
	bool extendedRedir = true;          // MPQD_EXTENDED_REDIR
	bool noSpawning = false;            // MPQD_NO_SPAWNING
	int shuntCount = 0;
	std::string iconPath;
};

// The patching flags a SEMPQ command asks for, as the patcher takes them; see PatcherFlags.h
unsigned long sempqFlags(const SEMPQCommand& cmd);

// What a SEMPQ command says about the program it's for, as the SEMPQ wizard
// gives it too, for buildSEMPQTarget
SEMPQTargetSettings sempqTargetSettings(const SEMPQCommand& cmd);

// The program a SEMPQ command is for, and how it's started and patched, as the
// SEMPQ keeps it. For a command the parser has taken, whose game is known.
PatchTarget sempqTarget(const SEMPQCommand& cmd);

class CommandParser
{
public:
	// Whether the command line is for the command line interface: its first
	// argument is one of the commands or an option. Anything else, such as a
	// file dropped on the exe or a shortcut's argument, is for the GUI.
	static bool IsCommandLine(int argc, char** argv);

	// Returns false on an error, which GetMessage then has
	bool ParseCommandLine(int argc, char** argv);

	CommandType GetCommandType() const { return m_commandType; }

	const PatchCommand& GetPatchCommand() const { return m_patchCommand; }
	const SEMPQCommand& GetSEMPQCommand() const { return m_sempqCommand; }
	// The folder --debug-log names, in the system code page, or empty
	const std::string& GetDebugLogFolder() const { return m_debugLogFolder; }

	bool IsHelpRequested() const { return m_helpRequested; }
	bool IsVersionRequested() const { return m_versionRequested; }

	const std::string& GetMessage() const { return m_message; }

private:
	CommandType m_commandType = CommandType::None;
	PatchCommand m_patchCommand;
	SEMPQCommand m_sempqCommand;
	std::string m_debugLogFolder;
	std::string m_message;
	bool m_helpRequested = false;
	bool m_versionRequested = false;
};
