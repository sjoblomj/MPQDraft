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

// Command types
enum class CommandType {
	None,           // No command (help/version requested or error)
	Patch,          // Patch and launch a game
	SEMPQ,          // Create a Self-Executing MPQ
	ListGames       // List supported games
};

// Parsed command line data for patch command
struct PatchCommand {
	std::string target;                 // Target executable path
	std::string parameters;             // Command-line parameters for target
	std::vector<std::string> mpqs;      // MPQ files to load
	std::vector<std::string> plugins;   // Plugin files to load
	std::vector<std::string> pluginOptions;  // Plugins' settings, as "name=value" or "id:name=value", in UTF-8
	bool extendedRedir = true;          // MPQD_EXTENDED_REDIR flag
	bool noSpawning = false;            // MPQD_NO_SPAWNING flag
	bool waitForDebugger = false;       // MPQD_WAIT_FOR_DEBUGGER flag
	std::string pluginLog;              // The file to keep what the plugins report in, or empty for none
	int shuntCount = 0;                 // Shunt count
};

// The patching flags a patch command asks for, as the patcher takes them; see PatcherFlags.h
unsigned long patchFlags(const PatchCommand& cmd);

// Parsed command line data for SEMPQ command
struct SEMPQCommand {
	SEMPQTargetMode mode = SEMPQTargetMode::SupportedGame;

	// Output
	std::string outputPath;             // Output SEMPQ file path
	bool overwrite = false;             // Replace the output file even if it isn't a SEMPQ
	std::string sempqName;              // Display name for the SEMPQ

	// Supported game mode
	std::string gameName;               // Game alias (e.g., "Starcraft", "StarEdit")

	// Custom registry mode
	std::string registryKey;            // Registry key
	std::string registryValue;          // Registry value name
	std::string exeFileName;            // Executable filename (spawn file)
	std::string targetFileName;         // Target filename for patching
	bool fullPath = false;              // Registry value is full path (MPQD_FULL_PATH)

	// Custom target mode
	std::string targetPath;             // Direct path to executable

	// Common options
	std::string mpqPath;                // MPQ file to embed
	std::vector<std::string> plugins;   // Plugin files to embed
	std::vector<std::string> pluginOptions;  // Plugins' settings, as "name=value" or "id:name=value", in UTF-8
	std::string parameters;             // Command-line parameters
	bool extendedRedir = true;          // MPQD_EXTENDED_REDIR flag
	bool noSpawning = false;            // MPQD_NO_SPAWNING flag
	int shuntCount = 0;                 // Shunt count
	std::string iconPath;               // Custom icon path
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

	// Parse command line arguments
	// Returns true on success, false on error
	bool ParseCommandLine(int argc, char** argv);

	// Get the command type
	CommandType GetCommandType() const { return m_commandType; }

	// Get parsed command data
	const PatchCommand& GetPatchCommand() const { return m_patchCommand; }
	const SEMPQCommand& GetSEMPQCommand() const { return m_sempqCommand; }
	// The folder --debug-log names, in the system code page, or empty
	const std::string& GetDebugLogFolder() const { return m_debugLogFolder; }

	// Check status flags
	bool IsHelpRequested() const { return m_helpRequested; }
	bool IsVersionRequested() const { return m_versionRequested; }

	// Get error/help message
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
