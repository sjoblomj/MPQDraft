/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PatchLimits.h : Checks a patch against the limits of the patching kernel

#ifndef PATCHLIMITS_H
#define PATCHLIMITS_H

#include <string>
#include "core/MPQDraftPlugin.h"
#include "core/PatcherApi.h"

// Returns NULL if the request is one this patcher can use, of its own size,
// with every pointer the patcher needs, and every path and text short enough,
// and otherwise a description of the problem. The MPQ names and the modules are
// only needed when their counts aren't 0. The language isn't checked here, as
// that takes PluginLoader. The other checks below assume this one passed.
const char* checkPatchRequest(const MPQDRAFTPATCHREQUEST* lpRequest);

// Returns NULL if the patch fits the fixed-size arrays that the patching kernel
// uses in the game process, and otherwise a description of the problem.
//
// Only modules to execute count as plugins. A SEMPQ passes every file embedded
// in it, including the patcher DLL, so the total number of modules isn't limited
// here.
const char* checkPatchLimits(DWORD nPatchMPQs, DWORD nModules, const MPQDRAFTPLUGINMODULE* lpModules);

// Returns NULL if the paths fit the patching kernel's buffers, and otherwise a
// description of the problem. A path that doesn't fit would be cut short, and so
// name a different file.
const char* checkPatchPaths(LPCSTR lpszTargetPath, DWORD nPatchMPQs, const LPCSTR* lplpszMPQNames);

// Returns NULL if the flags and the shunt count can be used together, and
// otherwise a description of the problem. With a shunt count, the game is only
// patched once it has restarted itself, as a process of its own, and with
// MPQD_NO_SPAWNING the patcher doesn't follow the game into the processes it
// starts, so the two together would patch nothing.
const char* checkPatchFlags(DWORD dwFlags, DWORD nShuntCount);

#endif // PATCHLIMITS_H
