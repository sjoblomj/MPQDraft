/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

#include <windows.h>
#include <set>

#ifndef QHOOKAPI_H
#define QHOOKAPI_H

// We're going to keep track of all the modules we've patched so that we don't
// do the same one and its decendants twice. This will significantly speed up
// recursive patching operations.
typedef std::set<HMODULE> ModuleSet;

// Finds one of a module's data directory entries, such as its import table
// (IMAGE_DIRECTORY_ENTRY_IMPORT). Returns ERROR_SUCCESS, ERROR_NOT_FOUND if the
// module has no such entry, or ERROR_NOACCESS if its headers can't be read.
DWORD FindDataDirectoryEntry(IN HMODULE hModule, IN DWORD iEntryIndex,
	OUT PVOID *lplpDirEntry, OUT OPTIONAL LPDWORD lpnEntrySize);

/*
	* PatchImportEntry *

	Patches a module's import table to redirect one imported function to a
	version you supply. PatchImportEntry returns the number of patches made, 
	or -1 on failure.

	The import table is a list of functions a module will call in other 
	modules, such as the Windows system DLLs. Calls made normally in the source
	will go through the import table to locate the function in a different
	module; this import table will be set up by Windows when the module in
	question is loaded. GetProcAddress, however, does not use the import table.
	Rather, it goes directly to the module the desired function is in, and 
	looks at its export table, which lists functions that module makes 
	available for other modules to import. For this reason, this function will
	not alter what is returned by GetProcAddress for a function, even if the
	function had been patched by PatchImportEntry.
*/
DWORD WINAPI PatchImportEntry(
	// The (root) module whose import table is to be patched. If this call is 
	// recursive, all modules imported by this module or any other module will 
	// be patched.
	IN HMODULE hHostProgram, 
	// The name of the module which is exporting the function which is being 
	// replaced in some module(s) import table. May be in any form recognized
	// by LoadLibrary; e.g. "kernel32", "kernel32.dll", 
	// "c:\windows\system32\kernel32.dll".
	IN LPCSTR lpszModuleName, 
	// The function which is to be replaced in import tables
	IN FARPROC pfnOldFunction, 
	// The function which is to replace the old function in import tables
	IN FARPROC pfnNewFunction, 
	// A set of modules that have already been patched. This function will
	// ignore any modules in this list, and add any not in the list to it.
	IN OUT ModuleSet *lpModuleSet,
	// Whether the function should execute recursively. If TRUE, this function
	// will be called (also recursively) on any modules imported by the 
	// specified module to be patched.
	IN OPTIONAL BOOL bRecurse = FALSE
);

// One function to redirect, for PatchImportEntries
struct IMPORTHOOK
{
	// The module exporting the function
	HMODULE hExportModule;
	// The function which is to be replaced in import tables
	FARPROC pfnOldFunction;
	// The function which is to replace it
	FARPROC pfnNewFunction;
	// Set to the number of import table entries replaced for this function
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

// This version of PatchImportEntry is identical to the previous one, but 
// allocates the ModuleSet internally. This version should NOT be used when
// the calling application expects to be able to manage the list of patched
// modules itself.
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