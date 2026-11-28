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
#include <string>
#include <vector>
#include <functional>
#include <cstdint>
#include <utility>

// Forward declaration (to avoid including Windows headers)
struct MPQDRAFTPLUGINMODULE;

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

	// Target settings
	bool useRegistry;
	std::string registryKey;
	std::string registryValue;
	bool valueIsFullPath;  // If true, registry value contains full path to .exe (not just directory)
	std::string targetPath;	// The program to start, by its path, when the registry isn't used. A relative path is taken from the SEMPQ's own folder.
	// The file names of the program to patch and the one to start, in the registry's folder.
	// With targetPath, targetFileName is the program to patch beside it, or empty for the same.
	std::string targetFileName;
	std::string spawnFileName;
	int shuntCount;

	// Flags and parameters
	uint32_t flags;
	std::string parameters;

	// Plugins (with full metadata including component/module IDs)
	std::vector<MPQDRAFTPLUGINMODULE> pluginModules;
};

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
