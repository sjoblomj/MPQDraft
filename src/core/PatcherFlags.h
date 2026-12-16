/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#if !defined(PATCHERFLAGS_H)
#define PATCHERFLAGS_H

// The modules in a SEMPQ that are MPQDraft's own
#define MPQDRAFT_COMPONENT 0x2f0b5f48
#define MPQDRAFTDLL_MODULE 0xa0fcc4e7
// The file names of plugins' modules in a SEMPQ; see ModuleNames.h
#define MPQDRAFT_NAMES_MODULE 0x9e3a6c21

// Patching flags
// Look in the patch MPQs first also for files the game opens from an archive it names
#define MPQD_EXTENDED_REDIR 0x10000
// Don't patch the processes the game starts
#define MPQD_NO_SPAWNING  0x20000
// For plugin authors: in each process the plugins are loaded in, wait for a debugger to attach before loading them, and then stop in it
#define MPQD_WAIT_FOR_DEBUGGER 0x100000

#endif
