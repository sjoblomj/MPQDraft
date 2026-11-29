/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// EmbeddedBinaries_other.cpp : Without Windows, there's no patcher DLL or SEMPQ
// stub to embed, so the program has neither

#include "app/EmbeddedBinaries.h"

SEMPQBinaries embeddedSEMPQBinaries()
{
	return SEMPQBinaries();
}

bool extractEmbeddedPatcherDLL(std::string& path)
{
	path.clear();
	return false;
}
