/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// SEMPQCreator.h - SEMPQ creation logic
//
// This file contains the core logic for creating Self-Executing MPQ (SEMPQ) files.

#ifndef SEMPQCREATOR_H
#define SEMPQCREATOR_H

#include "core/CoreMessage.h"
#include "core/PatchTarget.h"
#include <string>
#include <vector>
#include <functional>
#include <cstdint>
#include <utility>

// Forward declaration (to avoid including Windows headers)
struct MPQDRAFTPLUGINMODULE;
struct StubSettings;

// Progress callback function type
// Parameters: progress (0-100), status text
using ProgressCallback = std::function<void(int, const std::string&)>;

// Cancellation check function type
// Returns: true if operation should be cancelled
using CancellationCheck = std::function<bool()>;

// SEMPQ creation parameters
struct SEMPQCreationParams
{
	// Output file
	std::string outputPath;

	// SEMPQ settings
	std::string sempqName;
	std::string mpqPath;
	std::string iconPath;

	// The program to start and patch, and how
	PatchTarget target;

	// Plugins (with full metadata including component/module IDs)
	std::vector<MPQDRAFTPLUGINMODULE> pluginModules;
};

// How many bytes of text a SEMPQ's stub has room for: SEMPQ_STRINGS_ROOM in
// SEMPQData.h
size_t sempqTextRoom();

// How many bytes of the stub's room for text (sempqTextRoom) the target takes,
// as the stub keeps it (stubTextSize): each string with its terminator, and an
// empty one in none. A program by its path is kept as its folder, its file
// name and the file name of the program to patch.
size_t sempqTextSize(const PatchTarget& target);

// The settings the stub of a SEMPQ made from these parameters has, with that
// stamp. A program by its path is kept as its folder and file name.
StubSettings stubSettingsFor(const SEMPQCreationParams& params, uint32_t stamp);

// Whether a SEMPQ can be made from these parameters, which are in the system
// code page, as far as can be told before anything is written: the settings,
// the target, the plugins' files, whether the text fits in the stub, and, on
// Windows, the files: that the MPQ is there, that the SEMPQ wouldn't be saved
// over one of the files it's made from, and that the file it replaces can be.
// If not, says why. createSEMPQ checks first; the wizard checks before the
// page that makes the SEMPQ, so that what's wrong can still be put right.
bool checkSEMPQParams(const SEMPQCreationParams& params, CoreMessage& errorMessage);

// The part of checkSEMPQParams that looks at the files, which only Windows'
// half does, as only Windows can make SEMPQs
bool checkSEMPQFiles(const SEMPQCreationParams& params, CoreMessage& errorMessage);

// The SEMPQ's name, in ANSI, cut to what the stub can hold (31 bytes) without
// splitting a character in two. codePage 0 is the system's ANSI code page.
std::string cutSEMPQName(const std::string& name, unsigned int codePage = 0);

// Whether the file is a SEMPQ: a program with a SEMPQ's settings inside it.
// False for any other file, and for one that's missing or can't be read.
bool isSEMPQFile(const std::string& path);

// Where a SEMPQ's parts of MPQDraft come from: the stub, which every SEMPQ
// starts as, and the patcher DLL, which is packed into it. Each writes its file
// to the path given, in the system code page, replacing what's there, and
// returns false if it can't. MPQDraft has the two as resources of its own (see
// app/EmbeddedBinaries.h); the creator doesn't need to know.
struct SEMPQBinaries
{
	std::function<bool(const std::string& path)> writeStub;
	std::function<bool(const std::string& path)> writePatcherDLL;
};

// The two as files, by their paths in the system code page, which are copied
SEMPQBinaries sempqBinariesFromFiles(const std::string& stubPath, const std::string& patcherDLLPath);

/////////////////////////////////////////////////////////////////////////////
// SEMPQCreator - SEMPQ creation class
/////////////////////////////////////////////////////////////////////////////

class SEMPQCreator
{
public:
	explicit SEMPQCreator(SEMPQBinaries sempqBinaries) : binaries(std::move(sempqBinaries)) {}

	// Progress range constants (in %)
	static constexpr int WRITE_STUB_INITIAL_PROGRESS = 0;
	static constexpr int WRITE_PLUGINS_INITIAL_PROGRESS = 5;
	static constexpr int WRITE_PLUGINS_PROGRESS_SIZE = 15;
	static constexpr int WRITE_MPQ_INITIAL_PROGRESS = 20;
	static constexpr int WRITE_MPQ_PROGRESS_SIZE = 80;
	static constexpr int WRITE_FINISHED = 100;

	// Main entry point: Create a complete SEMPQ file
	// Returns true on success, false on failure
	// The file is written under another name beside outputPath, and only replaces
	// a file by that name once it's complete, so a failure leaves that file as it
	// was. Refuses an outputPath that's one of the files the SEMPQ is made from.
	// Calls progressCallback periodically with progress updates
	// Calls cancellationCheck periodically to check if operation should be cancelled
	bool createSEMPQ(
		const SEMPQCreationParams& params,
		ProgressCallback progressCallback,
		CancellationCheck cancellationCheck,
		CoreMessage& errorMessage
	);

private:
	SEMPQBinaries binaries;

	// Each step writes to filePath, the name the SEMPQ is written under until
	// it's complete. Errors name params.outputPath, which the user asked for.

	// Step 1: Write executable code (0% - 5%), which is quick, so it can't be cancelled
	bool writeStubToSEMPQ(
		const SEMPQCreationParams& params,
		const std::string& filePath,
		ProgressCallback progressCallback,
		CoreMessage& errorMessage
	);

	// Step 2: Write plugins (5% - 20%)
	bool writePluginsToSEMPQ(
		const SEMPQCreationParams& params,
		const std::string& filePath,
		ProgressCallback progressCallback,
		CancellationCheck cancellationCheck,
		CoreMessage& errorMessage
	);

	// Step 3: Write MPQ data (20% - 100%)
	bool writeMPQToSEMPQ(
		const SEMPQCreationParams& params,
		const std::string& filePath,
		ProgressCallback progressCallback,
		CancellationCheck cancellationCheck,
		CoreMessage& errorMessage
	);

	// Optional: Write custom icon to SEMPQ (called after writeStubToSEMPQ if iconPath is set)
	bool writeIconToSEMPQ(
		const SEMPQCreationParams& params,
		const std::string& filePath,
		ProgressCallback progressCallback,
		CancellationCheck cancellationCheck,
		CoreMessage& errorMessage
	);
};

#endif // SEMPQCREATOR_H
