/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// SEMPQCreator_other.cpp - Making SEMPQs on systems other than Windows,
// which can't, as writing an icon into the stub needs Windows' functions for
// resources. A SEMPQ can be told from its file, though.

#include "sempq/SEMPQCreator.h"
#include "core/MPQDraftPlugin.h"
#include "core/PEResources.h"
#include "sempq/SEMPQData.h"

bool isSEMPQFile(const std::string& path)
{
	// As SEMPQCreator_win.cpp has it, with the resource read from the file
	bool found = false;
	PEResourceLocation stubData;
	return findPEResource(path, "BIN", "STUBDATA", found, stubData) && found && stubData.size >= STUBDATASIZE;
}

bool SEMPQCreator::createSEMPQ(
	const SEMPQCreationParams& params,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
    (void)params;            // Suppress unused parameter warning
    (void)progressCallback;  // Suppress unused parameter warning
    (void)cancellationCheck; // Suppress unused parameter warning
	errorMessage = CoreMessage(CoreMessageCode::SEMPQOnlyOnWindows);
	return false;
}

bool SEMPQCreator::writeStubToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string&,
	ProgressCallback progressCallback,
	CoreMessage& errorMessage)
{
    (void)params;            // Suppress unused parameter warning
    (void)progressCallback;  // Suppress unused parameter warning
	errorMessage = CoreMessage(CoreMessageCode::SEMPQOnlyOnWindows);
	return false;
}

bool SEMPQCreator::writePluginsToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string&,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
    (void)params;            // Suppress unused parameter warning
    (void)progressCallback;  // Suppress unused parameter warning
    (void)cancellationCheck; // Suppress unused parameter warning
	errorMessage = CoreMessage(CoreMessageCode::SEMPQOnlyOnWindows);
	return false;
}

bool SEMPQCreator::writeMPQToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string&,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
    (void)params;            // Suppress unused parameter warning
    (void)progressCallback;  // Suppress unused parameter warning
    (void)cancellationCheck; // Suppress unused parameter warning
	errorMessage = CoreMessage(CoreMessageCode::SEMPQOnlyOnWindows);
	return false;
}

bool SEMPQCreator::writeIconToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string&,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
    (void)params;            // Suppress unused parameter warning
    (void)progressCallback;  // Suppress unused parameter warning
    (void)cancellationCheck; // Suppress unused parameter warning
	errorMessage = CoreMessage(CoreMessageCode::SEMPQOnlyOnWindows);
	return false;
}

SEMPQBinaries sempqBinariesFromFiles(const std::string&, const std::string&)
{
	return SEMPQBinaries();
}

// Nothing is written here, so the files needn't be looked at
bool checkSEMPQFiles(const SEMPQCreationParams&, CoreMessage&)
{
	return true;
}
