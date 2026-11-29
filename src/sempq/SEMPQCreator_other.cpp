/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// SEMPQCreator_other.cpp - Making SEMPQs on systems other than Windows,
// which can't, as it needs Windows' functions for resources

#include "sempq/SEMPQCreator.h"
#include "core/MPQDraftPlugin.h"

bool isSEMPQFile(const std::string&)
{
	return false;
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
