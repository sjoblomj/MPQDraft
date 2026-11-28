/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// EmbeddedBinaries.h : The patcher DLL and the SEMPQ stub, which MPQDraft's
// program carries as resources of its own (see resource_ids.h). Only the
// program knows they're there: the SEMPQ creator and the launcher are given
// them.

#ifndef EMBEDDEDBINARIES_H
#define EMBEDDEDBINARIES_H

#include <string>
#include "sempq/SEMPQCreator.h"

// The stub and the patcher DLL for SEMPQs, from this program's resources
SEMPQBinaries embeddedSEMPQBinaries();

// Writes the patcher DLL to a new temporary file, for one patch, and gives its
// path in the system code page. Whoever starts the game deletes it once it's
// done with it, and DeleteTemporaryFiles deletes any that are left. Returns
// false if it can't be written.
bool extractEmbeddedPatcherDLL(std::string& path);

#endif // EMBEDDEDBINARIES_H
