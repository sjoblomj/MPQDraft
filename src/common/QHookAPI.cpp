/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

#include "QHookAPI.h"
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

// Does the actual patching. The public functions merely set up some of the more peculiar parameters to this function before calling it. Also, this function may execute recursively, depending on whether we want to patch the import entry in all modules, or just a specific one. In the case of the former, we expect to have this function called for the EXE itself, and any DLLs that get loaded; this should account for all modules in the process. Returns the number of import table entries replaced, or (DWORD)-1 on failure.
DWORD PatchImportCore(
	// The module whose imports we are patching
	IN HMODULE hHostProgram,
	// The module exporting the function we are replacing in the import table. The reason this is needed is that there are many forms the module name may appear as in the import table, and we want to catch all of them that refer to the module exporting the function we're going to patch. So I figured why not just call GetModuleHandle on the string in the import table, and let Windows do the comparison for us?
	IN HMODULE hExportModule,
	// The function we're going to patch in the import table
	IN FARPROC pfnOldFunction,
	// The new function we're going to redirect the target to
	IN FARPROC pfnNewFunction,
	// Whether or not this function should call itself recursively to patch all modules imported by the one it was originally supposed to patch
	IN BOOL bRecurse,
	// A set of modules to exclude from patching. If the target module is in this list, this function immediately returns success. If not, the module is added to this list. If this is NULL (not recommended), all modules are patched.
	IN OUT OPTIONAL ModuleSet *pModules
	)
{
	assert(hHostProgram);
	assert(hExportModule);
	assert(pfnOldFunction);
	assert(pfnNewFunction);

	// First we need to make sure we're not getting called to patch a
	// module we've already done. So check the list of modules already patched.
	// If we haven't already patched it, add it to the module list and patch it.
	if (pModules)
	{
		ModuleSet::iterator itModule = pModules->find(hHostProgram);
		if (itModule != pModules->end())
			return 0;	// Been there, done that

		try
		{ pModules->insert(hHostProgram); }
		catch (...)
		{ return (DWORD)-1; }
	}

	// Find the import table for the module
	PIMAGE_IMPORT_DESCRIPTOR pImportDesc;
	DWORD nImportSize;
	DWORD dwFindResult = FindDataDirectoryEntry(hHostProgram, IMAGE_DIRECTORY_ENTRY_IMPORT, (PVOID *)&pImportDesc, &nImportSize);
	if (dwFindResult == ERROR_NOT_FOUND)
		return 0;
	if (dwFindResult != ERROR_SUCCESS)
		return (DWORD)-1;

	// The import table entries will be arranged according to the module that
	// they're imported from. So first we need to find the right module in the
	// import table.
	DWORD nPatchCount = 0;	// Number of patches made in this module and children

	for (DWORD iDescIndex = 0; ; iDescIndex++)
	{
		// Validate we're still within the import table bounds
		if ((iDescIndex + 1) * sizeof(IMAGE_IMPORT_DESCRIPTOR) > nImportSize)
			break;

		IMAGE_IMPORT_DESCRIPTOR importDesc;
		if (!SafeRead(&pImportDesc[iDescIndex], &importDesc, sizeof(importDesc)))
			return (DWORD)-1;

		// The table ends with an empty entry
		if (!importDesc.Name)
			break;

		char szImportName[MAX_PATH + 1];
		if (!SafeReadString((LPCSTR)((LPBYTE)hHostProgram + importDesc.Name),
				szImportName, sizeof(szImportName)))
			return (DWORD)-1;

		if (!szImportName[0])
			continue;

		HMODULE hChildModule = GetModuleHandle(szImportName);

		// Is this the module we're looking for?
		if (hChildModule != NULL && hChildModule != hExportModule)
		{
			// No. But if we're supposed to execute recursively, we need to patch
			// this module, as well.
			if (bRecurse)
			{
				DWORD nPatchesMade = PatchImportCore(hChildModule, hExportModule,
					pfnOldFunction, pfnNewFunction, bRecurse, pModules);
				if (nPatchesMade == (DWORD)-1)
					return (DWORD)-1;

				nPatchCount += nPatchesMade;
			}

			continue;
		}

		// Now that we've found the right module, there will be a table of straight
		// pointers to each of the functions imported from the module.
		// Technically these are IMAGE_THUNK_DATA entries, but for the purpose
		// of maintaining a single code branch for both 32-bit and 64-bit address
		// spaces, considering it a table of FARPROCs works much better.
		if (!importDesc.FirstThunk)
			continue;

		FARPROC *pThunk = (FARPROC *)
			((LPBYTE)hHostProgram + importDesc.FirstThunk);

		// Search through the whole table of imported functions
		for (DWORD iThunkIndex = 0; ; iThunkIndex++)
		{
			// Sanity check: don't iterate forever if the table is corrupted
			if (iThunkIndex > 10000)
				break;

			FARPROC pfnImport;
			if (!SafeRead(&pThunk[iThunkIndex], &pfnImport, sizeof(pfnImport)))
				return (DWORD)-1;

			// The table ends with an empty entry
			if (!pfnImport)
				break;

			// See if this is the function we're looking for
			if (pfnImport != pfnOldFunction)
				continue;	// Nope

			DWORD dwOldProtection, dwUnused;

			// If it is the one, we'll replace it. Usually the import table
			// will be write-protected, so we'll have to anull that before we
			// tweak the table. VirtualProtect is the function we want.
			if (!VirtualProtect(&pThunk[iThunkIndex], sizeof(pThunk[iThunkIndex]), PAGE_READWRITE, &dwOldProtection))
				return (DWORD)-1;

			SIZE_T nWritten = 0;
			BOOL bWritten = WriteProcessMemory(GetCurrentProcess(), &pThunk[iThunkIndex],
				&pfnNewFunction, sizeof(pfnNewFunction), &nWritten)
				&& nWritten == sizeof(pfnNewFunction);

			VirtualProtect(&pThunk[iThunkIndex], sizeof(pThunk[iThunkIndex]), dwOldProtection, &dwUnused);

			if (!bWritten)
				return (DWORD)-1;

			nPatchCount++;

			// While a module cannot link to the same function in an imported
			// module twice, there are two occasions when we might see the same
			// function address twice: when two or more exports are aliases to
			// the same function, and when something else has already hooked
			// some of the functions. In either case, we can't stop here.
		}
	}

	return nPatchCount;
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
	HMODULE hExportModule = GetModuleHandle(szModuleName);
	if (!hExportModule)
		return (DWORD)-1;

	// Do the patching itself
	return PatchImportCore(hHostProgram, hExportModule,
		pfnOldFunction, pfnNewFunction, bRecurse, lpModuleSet);
}
