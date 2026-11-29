/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#if !defined(PATCHERLIMITS_H)
#define PATCHERLIMITS_H

// These constants define the size of arrays used in the patching process.
// They're far more than any mod is expected to need, and were 8, 8 and 32
// until 2026. The arrays are fixed in size because what plugins hook is read
// from any of the game's threads without a lock.
#define MAX_PATCH_MPQS 64
#define MAX_MPQDRAFT_PLUGINS 32
#define MAX_AUXILIARY_MODULES 256

// Windows' MAX_PATH, the size of the patcher's path buffers and of what
// Windows' A functions take, for the code that's also built without Windows
#ifndef MAX_PATH
#define MAX_PATH 260
#endif

#endif
