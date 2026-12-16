/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

#include <windows.h>
#include <set>

#ifndef QHOOKAPI_H
#define QHOOKAPI_H

// The modules already patched, so that none is patched twice
typedef std::set<HMODULE> ModuleSet;

// Finds one of a module's data directory entries, such as its import table
// (IMAGE_DIRECTORY_ENTRY_IMPORT). Returns ERROR_SUCCESS, ERROR_NOT_FOUND if the
// module has no such entry, or ERROR_NOACCESS if its headers can't be read.
DWORD FindDataDirectoryEntry(IN HMODULE hModule, IN DWORD iEntryIndex,
	OUT PVOID *lplpDirEntry, OUT OPTIONAL LPDWORD lpnEntrySize);

/*
	* PatchImportEntry *

	Replaces a function in a module's import table, which holds the addresses
	of the functions the module calls in other modules. GetProcAddress doesn't
	use import tables, so it still gives the function that was replaced.
	Returns the number of entries replaced, or -1 on failure.
*/
DWORD WINAPI PatchImportEntry(
	// The module whose import table is patched
	IN HMODULE hHostProgram, 
	// The module that exports the function, in any form GetModuleHandle takes
	IN LPCSTR lpszModuleName, 
	IN FARPROC pfnOldFunction, 
	IN FARPROC pfnNewFunction, 
	// Modules to leave alone. Those patched are added to it.
	IN OUT ModuleSet *lpModuleSet,
	// Whether the modules it imports, and those they import, are patched too
	IN OPTIONAL BOOL bRecurse = FALSE
);

// One function to redirect, for PatchImportEntries
struct IMPORTHOOK
{
	// The module exporting the function
	HMODULE hExportModule;
	FARPROC pfnOldFunction;
	FARPROC pfnNewFunction;
	// Receives the number of entries replaced for this function
	DWORD nPatched;
};

/*
	* PatchImportEntries *

	Does what PatchImportEntry does for several functions at once, walking the
	modules only once. Returns the number of patches made for all of them, or
	-1 on failure, in which case some may have been made. A hook whose module
	isn't loaded is skipped, rather than failing the others.
*/
DWORD WINAPI PatchImportEntries(
	IN HMODULE hHostProgram,
	IN OUT IMPORTHOOK *lpHooks,
	IN DWORD nHooks,
	IN OUT ModuleSet *lpModuleSet,
	IN BOOL bRecurse);

// Decides what PatchImportTable replaces. Both functions are given lpContext.
struct IMPORTVISITOR
{
	// Whether to look at the functions a module imports from hExportModule.
	// hExportModule is NULL for a name GetModuleHandle doesn't know, such as
	// some API set names.
	BOOL (*WantsModule)(void *lpContext, HMODULE hExportModule);
	// Whether to replace an entry holding pfnCurrent, and with what, in
	// *lppfnNew
	BOOL (*Replace)(void *lpContext, HMODULE hExportModule, FARPROC pfnCurrent, FARPROC *lppfnNew);
	void *lpContext;
};

// Replaces entries in one module's import table, as the visitor decides,
// without going on to the modules it imports. It reads the tables as
// PatchImportEntry does. Returns the number of entries replaced, or -1 on
// failure, in which case some may have been replaced.
DWORD WINAPI PatchImportTable(IN HMODULE hModule, IN const IMPORTVISITOR *lpVisitor);

// Writes one import table entry, keeping its page's protection as it was,
// and keeping it executable meanwhile if it was. Returns FALSE on failure.
BOOL WriteImportEntry(IN FARPROC *lpEntry, IN FARPROC pfnNewFunction);

// The same, for a caller that doesn't keep a set of modules
inline DWORD WINAPI PatchImportEntry(
	IN HMODULE hHostProgram, 
	IN LPCSTR lpszModuleName, 
	IN FARPROC pfnOldFunction, 
	IN FARPROC pfnNewFunction, 
	IN OPTIONAL BOOL bRecurse = FALSE
)
{
	try
	{
		ModuleSet modules;

		return PatchImportEntry(hHostProgram, lpszModuleName, pfnOldFunction, pfnNewFunction, &modules, bRecurse);
	}
	catch (...)
	{ return (DWORD)-1; }
}

#endif