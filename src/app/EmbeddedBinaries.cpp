/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/EmbeddedBinaries.h"
#include <windows.h>
#include "app/resource_ids.h"
#include "common/QResource.h"

SEMPQBinaries embeddedSEMPQBinaries()
{
	SEMPQBinaries binaries;
	binaries.writeStub = [](const std::string& path) {
		return ExtractResource(NULL, MAKEINTRESOURCEA(IDR_SEMPQSTUB), "EXE", path.c_str()) != FALSE;
	};
	binaries.writePatcherDLL = [](const std::string& path) {
		return ExtractResource(NULL, MAKEINTRESOURCEA(IDR_PATCHERDLL), "DLL", path.c_str()) != FALSE;
	};
	return binaries;
}

bool extractEmbeddedPatcherDLL(std::string& path)
{
	char szPath[MAX_PATH + 1];
	if (!ExtractTempResource(NULL, MAKEINTRESOURCEA(IDR_PATCHERDLL), "DLL", szPath))
		return false;
	path = szPath;
	return true;
}
