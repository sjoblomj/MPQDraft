/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

#include "common/QHookAPI.h"
#include <winnt.h>
#include <assert.h>
#include <string.h>

using namespace std;

// Everything this file reads from a module goes through these functions. A module's tables may run into memory that can't be read: a packer may protect them, or another thread may unload the module. Reading through ReadProcessMemory makes that a failed call instead of an access violation, under any compiler. The original release caught the access violation with SEH, which only MSVC supports.

// Copies nSize bytes, failing if any of them can't be read
static BOOL SafeRead(IN LPCVOID lpAddress, OUT LPVOID lpBuffer, IN SIZE_T nSize)
{
	SIZE_T nRead = 0;
	return ReadProcessMemory(GetCurrentProcess(), lpAddress, lpBuffer, nSize, &nRead)
		&& nRead == nSize;
}

// Copies a null-terminated string that fits in the buffer, failing if it can't be read or is too long. It reads up to a page at a time, as reading past the end of a string that ends just before unreadable memory would fail.
static BOOL SafeReadString(IN LPCSTR lpszString, OUT LPSTR lpszBuffer, IN SIZE_T nBufferSize)
{
	const UINT_PTR nPageSize = 0x1000;

	for (SIZE_T nCopied = 0; nCopied < nBufferSize; )
	{
		UINT_PTR nAddress = (UINT_PTR)lpszString + nCopied;
		SIZE_T nChunk = nPageSize - nAddress % nPageSize;
		if (nChunk > nBufferSize - nCopied)
			nChunk = nBufferSize - nCopied;

		if (!SafeRead((LPCVOID)nAddress, lpszBuffer + nCopied, nChunk))
			return FALSE;

		if (memchr(lpszBuffer + nCopied, '\0', nChunk))
			return TRUE;

		nCopied += nChunk;
	}

	return FALSE;
}

// Get a given data directory entry from an HMODULE. The data directory contains entries for important sections in the module, such as the import and export tables. This requires a bit of parsing of the PE file format - just enough to determine that it's a PE file and find its data directory. Returns ERROR_SUCCESS, ERROR_NOT_FOUND if the module has no such entry, or ERROR_NOACCESS if its headers can't be read.
DWORD FindDataDirectoryEntry(
	// The module to find the desired data directory in
	IN HMODULE hModule,
	// The index of the desired data directory. See winnt.h for the list.
	IN DWORD iEntryIndex,
	// The pointer to the data directory
	OUT PVOID *lplpDirEntry,
	// The size of the data directory
	OUT OPTIONAL LPDWORD lpnEntrySize)
{
	assert(hModule);
	assert(lplpDirEntry);

	// The HMODULE is actually a pointer to the image's IMAGE_DOS_HEADER
	IMAGE_DOS_HEADER dosHeader;
	if (!SafeRead(hModule, &dosHeader, sizeof(dosHeader)))
		return ERROR_NOACCESS;

	// Check if it looks like a DOS header, and pass up the DOS header to
	// get to the Win32 (PE) header
	if (dosHeader.e_magic != IMAGE_DOS_SIGNATURE
		|| dosHeader.e_lfanew == 0)
		return ERROR_NOT_FOUND;

	// The DOS header contains a field that indicates the offset to the
	// Windows PE header.
	IMAGE_NT_HEADERS ntHeader;
	if (!SafeRead((LPBYTE)hModule + dosHeader.e_lfanew, &ntHeader, sizeof(ntHeader)))
		return ERROR_NOACCESS;

	// Verify that it's the proper file format for this address space
	if (ntHeader.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR_MAGIC)
		return ERROR_NOT_FOUND;

	// It's possible the directory entry in the table doesn't exist. The table
	// is variable size, to allow new entries to be created later.
	if (iEntryIndex >= ntHeader.OptionalHeader.NumberOfRvaAndSizes
		|| iEntryIndex >= IMAGE_NUMBEROF_DIRECTORY_ENTRIES)
		return ERROR_NOT_FOUND;

	// It's also possible that the entry in the table is empty
	const IMAGE_DATA_DIRECTORY &dirEntry = ntHeader.OptionalHeader.DataDirectory[iEntryIndex];
	if (!dirEntry.Size || !dirEntry.VirtualAddress)
		return ERROR_NOT_FOUND;

	// Return the info that is requested
	*lplpDirEntry = (PVOID)((LPBYTE)hModule + dirEntry.VirtualAddress);
	if (lpnEntrySize)
		*lpnEntrySize = dirEntry.Size;

	return ERROR_SUCCESS;
}

// The most descriptors read from one import table. The Windows loader reads up to the empty descriptor, so this only stops a corrupted table from being read for ever.
static const DWORD MAX_IMPORT_DESCRIPTORS = 10000;

// The most entries read from one module's table of functions imported from one module, for the same reason
static const DWORD MAX_IMPORT_THUNKS = 10000;

static BOOL IsExecutableProtection(IN DWORD dwProtection)
{
	return (dwProtection & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

static BOOL IsWritableProtection(IN DWORD dwProtection)
{
	return (dwProtection & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

BOOL WriteImportEntry(IN FARPROC *lpEntry, IN FARPROC pfnNewFunction)
{
	assert(lpEntry);

	MEMORY_BASIC_INFORMATION mbi;
	if (!VirtualQuery(lpEntry, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT)
		return FALSE;

	// Usually the import table is write-protected. It may share a page with code that another thread is running, so the page stays executable while it's written, if it was.
	const BOOL bProtect = !IsWritableProtection(mbi.Protect) || (mbi.Protect & PAGE_GUARD);
	DWORD dwOldProtection = 0, dwUnused;
	if (bProtect && !VirtualProtect(lpEntry, sizeof(*lpEntry),
			IsExecutableProtection(mbi.Protect) ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE, &dwOldProtection))
		return FALSE;

	SIZE_T nWritten = 0;
	const BOOL bWritten = WriteProcessMemory(GetCurrentProcess(), lpEntry,
		&pfnNewFunction, sizeof(pfnNewFunction), &nWritten)
		&& nWritten == sizeof(pfnNewFunction);

	if (bProtect)
		VirtualProtect(lpEntry, sizeof(*lpEntry), dwOldProtection, &dwUnused);

	return bWritten;
}

// Replaces what the visitor asks for in one table of imported functions, those imported from hExportModule. Returns the number of entries replaced, or (DWORD)-1 on failure.
static DWORD ReplaceThunks(IN FARPROC *pThunk, IN HMODULE hExportModule, IN const IMPORTVISITOR &visitor)
{
	const UINT_PTR nPageSize = 0x1000;
	FARPROC buffer[nPageSize / sizeof(FARPROC)];
	DWORD nPatchCount = 0;

	// The table is read a page at a time, as reading it an entry at a time takes a system call for each. A table may end just before memory that can't be read, so no read goes past the page it starts in.
	for (DWORD iThunkIndex = 0; iThunkIndex < MAX_IMPORT_THUNKS; )
	{
		const UINT_PTR nAddress = (UINT_PTR)&pThunk[iThunkIndex];
		DWORD nChunk = (DWORD)((nPageSize - nAddress % nPageSize) / sizeof(FARPROC));
		if (nChunk == 0)
			nChunk = 1;	// An entry that isn't aligned, and crosses into the next page
		if (nChunk > MAX_IMPORT_THUNKS - iThunkIndex)
			nChunk = MAX_IMPORT_THUNKS - iThunkIndex;

		if (!SafeRead(&pThunk[iThunkIndex], buffer, nChunk * sizeof(FARPROC)))
			return (DWORD)-1;

		for (DWORD i = 0; i < nChunk; i++, iThunkIndex++)
		{
			// The table ends with an empty entry
			if (!buffer[i])
				return nPatchCount;

			FARPROC pfnNew = NULL;
			if (!visitor.Replace(visitor.lpContext, hExportModule, buffer[i], &pfnNew) || pfnNew == buffer[i])
				continue;

			if (!WriteImportEntry(&pThunk[iThunkIndex], pfnNew))
				return (DWORD)-1;

			nPatchCount++;
		}
	}

	return nPatchCount;
}

// Called for each module a module imports from, before its table is patched, if it's loaded. Returns the number of entries it replaced, or (DWORD)-1 on failure.
typedef DWORD (*IMPORTEDMODULECALLBACK)(void *lpContext, HMODULE hImportedModule);

// Patches one module's import table, with what the visitor asks for, calling lpfnImported first for each module it imports from. Returns the number of entries replaced, or (DWORD)-1 on failure.
static DWORD WalkImportTable(IN HMODULE hModule, IN const IMPORTVISITOR &visitor,
	IN OPTIONAL IMPORTEDMODULECALLBACK lpfnImported, IN OPTIONAL void *lpImportedContext)
{
	// Find the import table for the module
	PIMAGE_IMPORT_DESCRIPTOR pImportDesc;
	DWORD dwFindResult = FindDataDirectoryEntry(hModule, IMAGE_DIRECTORY_ENTRY_IMPORT, (PVOID *)&pImportDesc, NULL);
	if (dwFindResult == ERROR_NOT_FOUND)
		return 0;
	if (dwFindResult != ERROR_SUCCESS)
		return (DWORD)-1;

	// The import table entries will be arranged according to the module that
	// they're imported from.
	DWORD nPatchCount = 0;

	// The table's size in the header isn't used, as the Windows loader doesn't use it either: it reads up to the empty descriptor. Some linkers and packers give a size that's too small, which would leave modules unpatched.
	for (DWORD iDescIndex = 0; iDescIndex < MAX_IMPORT_DESCRIPTORS; iDescIndex++)
	{
		IMAGE_IMPORT_DESCRIPTOR importDesc;
		if (!SafeRead(&pImportDesc[iDescIndex], &importDesc, sizeof(importDesc)))
			return (DWORD)-1;

		// The table ends with an empty entry
		if (!importDesc.Name)
			break;

		char szImportName[MAX_PATH + 1];
		if (!SafeReadString((LPCSTR)((LPBYTE)hModule + importDesc.Name),
				szImportName, sizeof(szImportName)))
			return (DWORD)-1;

		if (!szImportName[0])
			continue;

		// The reason the module is looked up is that there are many forms its name may appear as in the import table, and we want to catch all of them that refer to the module exporting the function we're going to patch. So I figured why not just call GetModuleHandle on the string in the import table, and let Windows do the comparison for us? It doesn't know some names, such as some API set names, which are then NULL.
		HMODULE hImportedModule = GetModuleHandleA(szImportName);

		if (lpfnImported && hImportedModule)
		{
			DWORD nPatchesMade = lpfnImported(lpImportedContext, hImportedModule);
			if (nPatchesMade == (DWORD)-1)
				return (DWORD)-1;

			nPatchCount += nPatchesMade;
		}

		if (!importDesc.FirstThunk || !visitor.WantsModule(visitor.lpContext, hImportedModule))
			continue;

		// There will be a table of straight pointers to each of the functions
		// imported from the module. Technically these are IMAGE_THUNK_DATA
		// entries, but for the purpose of maintaining a single code branch for
		// both 32-bit and 64-bit address spaces, considering it a table of
		// FARPROCs works much better.
		DWORD nPatchesMade = ReplaceThunks((FARPROC *)((LPBYTE)hModule + importDesc.FirstThunk),
			hImportedModule, visitor);
		if (nPatchesMade == (DWORD)-1)
			return (DWORD)-1;

		nPatchCount += nPatchesMade;
	}

	return nPatchCount;
}

DWORD WINAPI PatchImportTable(IN HMODULE hModule, IN const IMPORTVISITOR *lpVisitor)
{
	if (!hModule || !lpVisitor || !lpVisitor->WantsModule || !lpVisitor->Replace)
		return (DWORD)-1;

	return WalkImportTable(hModule, *lpVisitor, NULL, NULL);
}

// What PatchImportCore works with, as the context of its visitor and callback
struct HOOKWALK
{
	IMPORTHOOK *lpHooks;
	DWORD nHooks;
	BOOL bRecurse;
	ModuleSet *pModules;
};

// Whether any hook is for a function of the module. A module GetModuleHandle doesn't know may be any of them.
static BOOL HooksWantModule(IN void *lpContext, IN HMODULE hExportModule)
{
	const HOOKWALK &walk = *(const HOOKWALK *)lpContext;
	for (DWORD iHook = 0; iHook < walk.nHooks; iHook++)
	{
		if (!hExportModule || walk.lpHooks[iHook].hExportModule == hExportModule)
			return TRUE;
	}
	return FALSE;
}

static BOOL HooksReplace(IN void *lpContext, IN HMODULE hExportModule, IN FARPROC pfnCurrent, OUT FARPROC *lppfnNew)
{
	const HOOKWALK &walk = *(const HOOKWALK *)lpContext;
	for (DWORD iHook = 0; iHook < walk.nHooks; iHook++)
	{
		IMPORTHOOK &hook = walk.lpHooks[iHook];
		if ((hExportModule && hook.hExportModule != hExportModule) || pfnCurrent != hook.pfnOldFunction)
			continue;

		// While a module cannot link to the same function in an imported module twice, there are two occasions when we might see the same function address twice: when two or more exports are aliases to the same function, and when something else has already hooked some of the functions. In either case, every entry is replaced, but each only once.
		*lppfnNew = hook.pfnNewFunction;
		hook.nPatched++;
		return TRUE;
	}
	return FALSE;
}

static DWORD PatchImportCore(IN HMODULE hHostProgram, IN HOOKWALK &walk);

static DWORD PatchImportedModule(IN void *lpContext, IN HMODULE hImportedModule)
{
	return PatchImportCore(hImportedModule, *(HOOKWALK *)lpContext);
}

// Does the actual patching. The public functions merely set up some of the more peculiar parameters to this function before calling it. Also, this function may execute recursively, depending on whether we want to patch the import entries in all modules, or just a specific one. In the case of the former, we expect to have this function called for the EXE itself, and any DLLs that get loaded; this should account for all modules in the process. The modules imported from are patched too, including those exporting the functions: they may import the other hooks' functions. Returns the number of import table entries replaced, or (DWORD)-1 on failure.
static DWORD PatchImportCore(IN HMODULE hHostProgram, IN HOOKWALK &walk)
{
	assert(hHostProgram);

	// First we need to make sure we're not getting called to patch a
	// module we've already done. So check the list of modules already patched.
	// If we haven't already patched it, add it to the module list and patch it.
	if (walk.pModules->find(hHostProgram) != walk.pModules->end())
		return 0;	// Been there, done that

	try
	{ walk.pModules->insert(hHostProgram); }
	catch (...)
	{ return (DWORD)-1; }

	const IMPORTVISITOR visitor = { HooksWantModule, HooksReplace, &walk };
	return WalkImportTable(hHostProgram, visitor, walk.bRecurse ? PatchImportedModule : NULL, &walk);
}

DWORD WINAPI PatchImportEntries(
	IN HMODULE hHostProgram,
	IN OUT IMPORTHOOK *lpHooks,
	IN DWORD nHooks,
	IN OUT ModuleSet *lpModuleSet,
	IN BOOL bRecurse)
{
	if (!hHostProgram || (nHooks && !lpHooks) || !lpModuleSet)
		return (DWORD)-1;

	for (DWORD iHook = 0; iHook < nHooks; iHook++)
	{
		if (!lpHooks[iHook].pfnOldFunction || !lpHooks[iHook].pfnNewFunction)
			return (DWORD)-1;
		lpHooks[iHook].nPatched = 0;
	}

	HOOKWALK walk = { lpHooks, nHooks, bRecurse, lpModuleSet };
	return PatchImportCore(hHostProgram, walk);
}

// This is actually just a thin wrapper around PatchImportCore. All it does is
// get the HMODULE from the exporting module name, and then call PatchImportCore.
DWORD WINAPI PatchImportEntry(
	IN HMODULE hHostProgram,
	IN LPCSTR lpszModuleName,
	IN FARPROC pfnOldFunction,
	IN FARPROC pfnNewFunction,
	IN OUT ModuleSet *lpModuleSet,
	IN BOOL bRecurse)
{
	assert(lpszModuleName);
	assert(lpModuleSet);

	if (!hHostProgram || !lpszModuleName || !pfnOldFunction || !pfnNewFunction || !lpModuleSet)
		return (DWORD)-1;

	char szModuleName[MAX_PATH + 1];
	if (!SafeReadString(lpszModuleName, szModuleName, sizeof(szModuleName)) || !szModuleName[0])
		return (DWORD)-1;

	// Look up the module that is being imported from. This seems really weird,
	// but it was the most reliable way I could think of of checking whether a
	// module being imported from is equal to a module that we've already
	// patched, as there can be many file name forms in the import table (or
	// specified by the caller, for that matter).
	HMODULE hExportModule = GetModuleHandleA(szModuleName);
	if (!hExportModule)
		return (DWORD)-1;

	// Do the patching itself
	IMPORTHOOK hook = { hExportModule, pfnOldFunction, pfnNewFunction, 0 };
	return PatchImportEntries(hHostProgram, &hook, 1, lpModuleSet, bRecurse);
}

