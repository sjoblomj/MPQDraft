/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "common/QDebug.h"
#include "dll/Patcher.h"
#include "core/PatcherApi.h"
#include "core/PatcherLimits.h"
#include "common/QInjectDLL.h"

// The maximum length of a patch context name
#define CONTEXT_NAME_LENGTH 48

// The template used to create the name of the patch context based on MPQDraft's process ID
const char szSectionName[] = "MPQDRAFT_%08lx_SECTION";
// The same with a number added, for when that name is taken
const char szNumberedSectionName[] = "MPQDRAFT_%08lx_SECTION_%lu";

// Copies a text into one of the context's arrays, cut off if it's too long, or leaves it empty
template <size_t nSize>
static void CopyText(char (&szTo)[nSize], IN OPTIONAL LPCSTR lpszFrom)
{
	strncpy(szTo, lpszFrom ? lpszFrom : "", nSize - 1);
	szTo[nSize - 1] = '\0';
}

BOOL CreatePatchContext(IN const MPQDRAFTPATCHREQUEST &request, IN LPCSTR lpszMPQDraftDir, OUT OWNPATCHCONTEXT &context)
{
	context = OWNPATCHCONTEXT();
	const DWORD nPatchMPQs = request.nMPQs, nModules = request.nModules;
	const LPCSTR lpszTargetPath = request.lpszTargetPath ? request.lpszTargetPath : request.lpszProgramPath;

	for (DWORD i = 0; i < nPatchMPQs; i++)
		QDebugWriteEntry("CreatePatchContext() : MPQ #%lu: %s", i, request.lplpszMPQs[i]);
	QDebugWriteEntry("CreatePatchContext() : Patch target: %s", lpszTargetPath);

	// We'll do the easy stuff first: compute the size of the context
	DWORD dwContextSize = sizeof(MPQDRAFTPATCHCONTEXT) 
		+ nPatchMPQs * MPQDRAFT_MAX_PATH
		+ nModules * sizeof(MPQDRAFTPLUGINMODULE);

	// Create the context name. This is a bit of a hack to allow waiting for completion to occur
	char szContextName[CONTEXT_NAME_LENGTH] = "";
	sprintf(szContextName, szSectionName, GetCurrentProcessId());

	// Create the context itself. A game keeps its section for as long as it runs, and one from an earlier run, started by a process that had the ID this one has now, still has a section by our name. CreateFileMapping then opens that one. It isn't ours to write to, as the game is still using it, and it may be smaller than what we need, so another name is used.
	context.hContext = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, 
		PAGE_READWRITE | SEC_COMMIT, 0, dwContextSize, szContextName);
	for (DWORD nNumber = 2; context.hContext && GetLastError() == ERROR_ALREADY_EXISTS; nNumber++)
	{
		CloseHandle(context.hContext);

		sprintf(szContextName, szNumberedSectionName, GetCurrentProcessId(), nNumber);
		context.hContext = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, 
			PAGE_READWRITE | SEC_COMMIT, 0, dwContextSize, szContextName);
	}

	// Its name is new, as the section's is, as every process that holds it also holds the section
	char szRunningName[sizeof(((MPQDRAFTPATCHCONTEXT *)NULL)->szRunningName)] = "";
	sprintf(szRunningName, "%s_RUNNING", szContextName);
	context.hRunning = context.hContext ? CreateEventA(NULL, TRUE, FALSE, szRunningName) : NULL;
	if (context.hContext && !context.hRunning)
	{
		CloseHandle(context.hContext);
		context.hContext = NULL;
	}

	if (context.hContext)
	{
		// Map the context so that we can fill it in
		MPQDRAFTPATCHCONTEXT *pContext = (MPQDRAFTPATCHCONTEXT *)MapViewOfFile(context.hContext, FILE_MAP_WRITE, 0, 0, 0);

		if (pContext)
		{
			// Fresh start
			ZeroMemory(pContext, dwContextSize);

			// Set the basic members of the context
			pContext->dwSize = dwContextSize;
			pContext->dwFlags = request.dwFlags;

			pContext->nPatchMPQs = nPatchMPQs;
			pContext->nModules = nModules;

			CopyText(pContext->szMPQDraftDir, lpszMPQDraftDir);
			CopyText(pContext->szTargetPath, lpszTargetPath);
			pContext->nShuntCount = request.nShuntCount;
			CopyText(pContext->szLanguage, request.lpszLanguage);
			CopyText(pContext->szReportFile, request.lpszReportFile);
			CopyText(pContext->szDebugLogFolder, request.lpszDebugLogFolder);
			strcpy(pContext->szRunningName, szRunningName);

			// Compute offsets for the MPQs and modules from array sizes
			pContext->dwMPQNamesOffset = sizeof(MPQDRAFTPATCHCONTEXT);
			pContext->dwModulesOffset = pContext->dwMPQNamesOffset
				+ nPatchMPQs * MPQDRAFT_MAX_PATH;
	
			// Copy the MPQ paths
			LPSTR lpszMPQPath = (LPSTR)pContext + pContext->dwMPQNamesOffset;
			for (DWORD iMPQ = 0; iMPQ < nPatchMPQs; iMPQ++, lpszMPQPath += MPQDRAFT_MAX_PATH)
			{
				strncpy(lpszMPQPath, request.lplpszMPQs[iMPQ], MPQDRAFT_MAX_PATH);
				lpszMPQPath[MPQDRAFT_MAX_PATH - 1] = '\0';
			}

			// Copy the modules
			MPQDRAFTPLUGINMODULE *lpModules = (MPQDRAFTPLUGINMODULE *)((UINT_PTR)pContext 
				+ pContext->dwModulesOffset);
			for (DWORD iModule = 0; iModule < nModules; iModule++)
				memcpy(&lpModules[iModule], &request.lpModules[iModule], sizeof(MPQDRAFTPLUGINMODULE));

			context.lpContext = pContext;
			return TRUE;
		}

		// Clean up on failure
		CloseHandle(context.hContext);
		CloseHandle(context.hRunning);
		context = OWNPATCHCONTEXT();
	}

	return FALSE;
}

BOOL IsValidPatcherData(IN LPCVOID lpData, IN DWORD nDataSize)
{
	if (!lpData || nDataSize != sizeof(MPQDRAFTPATCHERDATA))
		return FALSE;

	return ((const MPQDRAFTPATCHERDATA *)lpData)->hPatchContext != NULL;
}

BOOL DuplicatePatchContextInChild(
	IN HANDLE hChildProcess,
	IN HANDLE hCurrentContext,
	OUT HANDLE &rhChildContext
)
{
	assert(hChildProcess);	// NULL if invalid
	assert(hCurrentContext);	// NULL if invalid

	return DuplicateHandle(GetCurrentProcess(), hCurrentContext, hChildProcess,
		&rhChildContext, 0, FALSE, DUPLICATE_SAME_ACCESS);
}

// Whether a string in the context ends within its array
template <size_t nSize>
static bool EndsWithin(const char (&szText)[nSize])
{
	return memchr(szText, '\0', nSize) != NULL;
}

const MPQDRAFTPATCHCONTEXT *OpenContextHandle(IN HANDLE hContext)
{
	assert(hContext);	// NULL if invalid

	const MPQDRAFTPATCHCONTEXT *lpContext = (const MPQDRAFTPATCHCONTEXT *)MapViewOfFile(hContext, FILE_MAP_READ, 0, 0, 0);
	if (!lpContext)
		return NULL;

	// What's mapped, which the context's own size has to fit in
	MEMORY_BASIC_INFORMATION memory;
	const SIZE_T nMapped = VirtualQuery(lpContext, &memory, sizeof(memory)) ? memory.RegionSize : 0;
	const ULONGLONG nSize = nMapped >= sizeof(MPQDRAFTPATCHCONTEXT) ? lpContext->dwSize : 0;
	const bool bValid = nSize >= sizeof(MPQDRAFTPATCHCONTEXT) && nSize <= nMapped
		&& lpContext->nPatchMPQs <= MAX_PATCH_MPQS
		&& (ULONGLONG)lpContext->dwMPQNamesOffset + (ULONGLONG)lpContext->nPatchMPQs * MPQDRAFT_MAX_PATH <= nSize
		&& (ULONGLONG)lpContext->dwModulesOffset + (ULONGLONG)lpContext->nModules * sizeof(MPQDRAFTPLUGINMODULE) <= nSize
		&& EndsWithin(lpContext->szTargetPath) && EndsWithin(lpContext->szMPQDraftDir) && EndsWithin(lpContext->szLanguage)
		&& EndsWithin(lpContext->szReportFile) && EndsWithin(lpContext->szDebugLogFolder) && EndsWithin(lpContext->szRunningName);
	if (!bValid)
	{
		QDebugWriteEntry("OpenContextHandle : The patch context isn't valid");
		UnmapViewOfFile(lpContext);
		return NULL;
	}
	return lpContext;
}

void CloseContext(IN HANDLE hContext, IN const MPQDRAFTPATCHCONTEXT *lpContext)
{
	assert(hContext);
	assert(lpContext);

	UnmapViewOfFile(lpContext);

	CloseHandle(hContext);
}

void WaitForContextClose(IN LPCSTR lpszRunningName)
{
	// This is an evil but effective hack to wait for patching completion. We give a HANDLE to the event to every process that's waited for, and these are closed when the process closes. Internally, the objects that HANDLEs refer to are reference-counted, based on the number of open HANDLEs. So we're going to sit here and wait until the reference count reaches 0, at which point we won't be able to open it by its name anymore. It used to be the section's, which every process the game starts holds, so a helper of the game's that ran on after it kept MPQDraft waiting.
	HANDLE hRunning = OpenEventA(SYNCHRONIZE, FALSE, lpszRunningName);
	while (hRunning)
	{
		// It's still there. The patch is still going. Close the handle and wait a bit before trying again.
		CloseHandle(hRunning);

		Sleep(1000);

		hRunning = OpenEventA(SYNCHRONIZE, FALSE, lpszRunningName);
	}

	// It's not there. The patching process is finished.
}

// Whether the process runs a 64-bit program. On 64-bit Windows, every 32-bit process, as this one, runs under WOW64, and no 64-bit one does.
static BOOL Is64BitProcess(IN HANDLE hProcess)
{
	BOOL bSelfUnderWow64 = FALSE, bUnderWow64 = FALSE;
	if (!IsWow64Process(GetCurrentProcess(), &bSelfUnderWow64) || !bSelfUnderWow64)
		return FALSE;	// A 32-bit Windows has no 64-bit programs

	return IsWow64Process(hProcess, &bUnderWow64) && !bUnderWow64;
}

BOOL CreateAndPatchProcess(
	IN const NEWPROCESS &process,
	IN const MPQDRAFTPATCHERDATA &patcherData,
	IN LPPATCHERENTRYPOINT pfnEntryPoint,
	OUT LPPROCESS_INFORMATION lpProcessInformation,
	OUT OPTIONAL DWORD *lpdwFailedAt
)
{
	assert(patcherData.hPatchContext);
	assert(pfnEntryPoint);

	memset(lpProcessInformation, 0, sizeof(*lpProcessInformation));
	DWORD dwFailedAt = PATCH_FAILED_AT_START;

	// First, create the target process. Use the supplied parameters, but create it suspended so that we can inject into it. If the caller doesn't want it suspended, we'll resume it later.
	if (!CreateProcessA(process.lpszApplicationName, process.lpszCommandLine, process.lpProcessAttributes, process.lpThreadAttributes,
		process.bInheritHandles, process.dwCreationFlags | CREATE_SUSPENDED, process.lpEnvironment, process.lpszCurrentDirectory,
		process.lpStartupInfo, lpProcessInformation))
	{
		if (lpdwFailedAt)
			*lpdwFailedAt = dwFailedAt;
		return FALSE;
	}

	// Our loader is 32-bit code, so a 64-bit process can't be patched
	DWORD dwError = ERROR_SUCCESS;
	if (Is64BitProcess(lpProcessInformation->hProcess))
	{
		if (patcherData.nProcessDepth > 0)
		{
			// A patched game started it, such as a helper program of its own. It runs as it is, as it would without MPQDraft.
			if (!(process.dwCreationFlags & CREATE_SUSPENDED))
				ResumeThread(lpProcessInformation->hThread);
			return TRUE;
		}

		// It's the program we were asked to start, where there's then nothing we can do
		dwFailedAt = PATCH_FAILED_64_BIT;
		dwError = ERROR_BAD_EXE_FORMAT;
	}

	// Next, inject the context into the process
	MPQDRAFTPATCHERDATA childData = patcherData;
	childData.hPatchContext = childData.hRunning = NULL;

	if (dwFailedAt != PATCH_FAILED_64_BIT && DuplicatePatchContextInChild(lpProcessInformation->hProcess, patcherData.hPatchContext, childData.hPatchContext)
		&& (!patcherData.hRunning || DuplicateHandle(GetCurrentProcess(), patcherData.hRunning, lpProcessInformation->hProcess, &childData.hRunning, 0, FALSE, DUPLICATE_SAME_ACCESS)))
	{
		// Then inject the DLL
		if (InjectDLLIntoProcessV3(lpProcessInformation->hProcess, lpProcessInformation->hThread, NULL, pfnEntryPoint, &childData, sizeof(childData)))
		{
			// Patching is done. What we do next depends on what the caller wants - specifically, whether the process is to be created suspended
			if (!(process.dwCreationFlags & CREATE_SUSPENDED))
				ResumeThread(lpProcessInformation->hThread);	// Let 'er rip

			return TRUE;
		}
	}

	// Failure. Clean up the process, and leave the caller with the error that stopped us, and no handles to close a second time.
	if (dwFailedAt != PATCH_FAILED_64_BIT)
	{
		dwFailedAt = PATCH_FAILED_AT_INJECTION;
		dwError = GetLastError();
	}

	TerminateProcess(lpProcessInformation->hProcess, 0);

	CloseHandle(lpProcessInformation->hProcess);
	CloseHandle(lpProcessInformation->hThread);
	memset(lpProcessInformation, 0, sizeof(*lpProcessInformation));

	if (lpdwFailedAt)
		*lpdwFailedAt = dwFailedAt;
	SetLastError(dwError);
	return FALSE;
}
