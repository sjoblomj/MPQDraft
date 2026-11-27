/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include "../common/QDebug.h"
#include "Patcher.h"
#include "../core/PatcherApi.h"
#include "../common/QInjectDLL.h"
#include "../core/PluginLoader.h"

// The maximum length of a patch context name
#define CONTEXT_NAME_LENGTH 48

// The template used to create the name of the patch context based on MPQDraft's process ID
const char szSectionName[] = "MPQDRAFT_%08lx_SECTION";
// The same with a number added, for when that name is taken
const char szNumberedSectionName[] = "MPQDRAFT_%08lx_SECTION_%lu";
// The name of the section CreatePatchContext made last, which WaitForContextClose waits for
static char szOwnContextName[CONTEXT_NAME_LENGTH] = "";

// The language plugins are told in the game, as given to MPQDraftSetLanguage
static char szLaunchLanguage[16] = "";

// Exported. Sets the language plugins in the games MPQDraftPatcher starts are
// told, as a language tag such as "sv". NULL or an empty string tells them the
// Windows display language, as they're told if this is never called. Returns
// FALSE, changing nothing, if it isn't a language tag.
extern "C" BOOL WINAPI MPQDraftSetLanguage(IN LPCSTR lpszLanguage)
{
	if (!lpszLanguage || !*lpszLanguage)
	{
		szLaunchLanguage[0] = '\0';
		return TRUE;
	}
	if (!IsLanguageTag(lpszLanguage))
		return FALSE;
	strcpy(szLaunchLanguage, lpszLanguage);
	return TRUE;
}

// Exported. Gives the host that new-style plugins get when MPQDraftPatcher
// loads them in this process, to prepare the game; see MPQDraftSetHostPtr.
extern "C" void WINAPI MPQDraftSetHost(IN OPTIONAL const MPQDRAFTHOST2 *lpHost)
{
	SetSetupHost(lpHost);
}

// The file that collects what plugins report in the game, as given to MPQDraftSetReportFile
static char szLaunchReportFile[MPQDRAFT_MAX_PATH] = "";

// Exported. Names the file that collects what new-style plugins report in the
// games MPQDraftPatcher starts; see GameReports.h. NULL or an empty string, as
// if this is never called, means the reports aren't collected. Returns FALSE,
// changing nothing, if the path is too long.
extern "C" BOOL WINAPI MPQDraftSetReportFile(IN LPCSTR lpszReportFile)
{
	if (!lpszReportFile)
		lpszReportFile = "";
	if (strlen(lpszReportFile) >= sizeof(szLaunchReportFile))
		return FALSE;
	strcpy(szLaunchReportFile, lpszReportFile);
	return TRUE;
}

LPCSTR GetLaunchReportFile()
{
	return szLaunchReportFile;
}

BOOL CreatePatchContext(
	// Various patching flags
	IN DWORD dwFlags,
	// The directory that "MPQDraft" (the program that began the patching session) is running in
	IN LPCSTR lpszMPQDraftDir,
	// The path of the patch target. If we're only patching a single program, this will be the program we want to load the MPQs and plugins in. We have to inject into all processes, but only this one will have the custom stuff loaded.
	IN LPCSTR lpszTargetPath,
	// The shunt count for the target, or 0 if shunting is not to be used
	IN OPTIONAL DWORD nShuntCount,
	// The number of patch MPQs to load in the target
	IN OPTIONAL DWORD nPatchMPQs,
	// The number of auxiliary modules to register with the plugin server, and possibly load as plugins
	IN OPTIONAL DWORD nAuxModules,
	// The array of MPQ names to load
	IN OPTIONAL LPCSTR *lplpszMPQNames, 
	// The auxiliary modules to load. Modules that are flagged as executable will be loaded as plugins. Earlier ones have a lower priority.
	IN OPTIONAL const MPQDRAFTPLUGINMODULE *lpAuxModules,

	// The memory mapped file HANDLE for the patch context
	OUT HANDLE &rhContext,
	// The patch context itself
	OUT MPQDRAFTPATCHCONTEXT **ppContext,
	OUT HANDLE &rhRunning
)
{
	// MPQDraftPatcherStart has checked these with checkPatchArguments; the asserts only catch new callers in debug builds
	assert(lpszMPQDraftDir);

	assert(lpszTargetPath);

	assert(ppContext);

	// If there are patch MPQs specified, verify the list is valid, and log them
	if (nPatchMPQs)
	{
		assert(lplpszMPQNames);

		for (DWORD i = 0; i < nPatchMPQs; i++)
		{
			assert(lplpszMPQNames[i]);

			QDebugWriteEntry("CreatePatchContext() : MPQ #%lu: %s", i, lplpszMPQNames[i]);
		}
	}	

	if (nAuxModules)
		assert(lpAuxModules);

	QDebugWriteEntry("CreatePatchContext() : Patch target: %s", lpszTargetPath);

	// We'll do the easy stuff first: compute the size of the context
	DWORD dwContextSize = sizeof(MPQDRAFTPATCHCONTEXT) 
		+ nPatchMPQs * MPQDRAFT_MAX_PATH
		+ nAuxModules * sizeof(MPQDRAFTPLUGINMODULE);

	// Create the context name. This is a bit of a hack to allow waiting for completion to occur
	char szContextName[CONTEXT_NAME_LENGTH] = "";
	sprintf(szContextName, szSectionName, GetCurrentProcessId());

	// Create the context itself. A game keeps its section for as long as it runs, and one from an earlier run, started by a process that had the ID this one has now, still has a section by our name. CreateFileMapping then opens that one. It isn't ours to write to, as the game is still using it, and it may be smaller than what we need, so another name is used.
	rhContext = CreateFileMapping(INVALID_HANDLE_VALUE, NULL, 
		PAGE_READWRITE | SEC_COMMIT, 0, dwContextSize, szContextName);
	for (DWORD nNumber = 2; rhContext && GetLastError() == ERROR_ALREADY_EXISTS; nNumber++)
	{
		CloseHandle(rhContext);

		sprintf(szContextName, szNumberedSectionName, GetCurrentProcessId(), nNumber);
		rhContext = CreateFileMapping(INVALID_HANDLE_VALUE, NULL, 
			PAGE_READWRITE | SEC_COMMIT, 0, dwContextSize, szContextName);
	}

	// Its name is new, as the section's is, as every process that holds it also holds the section
	char szRunningName[sizeof(((MPQDRAFTPATCHCONTEXT *)NULL)->szRunningName)] = "";
	sprintf(szRunningName, "%s_RUNNING", szContextName);
	rhRunning = rhContext ? CreateEventA(NULL, TRUE, FALSE, szRunningName) : NULL;
	if (rhContext && !rhRunning)
	{
		CloseHandle(rhContext);
		rhContext = NULL;
	}

	if (rhContext)
	{
		strcpy(szOwnContextName, szContextName);

		// Map the context so that we can fill it in
		MPQDRAFTPATCHCONTEXT *pContext = (MPQDRAFTPATCHCONTEXT *)MapViewOfFile(rhContext, FILE_MAP_WRITE, 0, 0, 0);

		if (pContext)
		{
			// Fresh start
			ZeroMemory(pContext, dwContextSize);

			// Set the basic members of the context
			pContext->dwSize = dwContextSize;
			pContext->dwFlags = dwFlags;

			pContext->nPatchMPQs = nPatchMPQs;
			pContext->nModules = nAuxModules;

			strncpy(pContext->szMPQDraftDir, lpszMPQDraftDir, MPQDRAFT_MAX_PATH);
			pContext->szMPQDraftDir[MPQDRAFT_MAX_PATH - 1] = '\0';

			strncpy(pContext->szTargetPath, lpszTargetPath, MPQDRAFT_MAX_PATH);
			pContext->szTargetPath[MPQDRAFT_MAX_PATH - 1] = '\0';
			pContext->nShuntCount = /*pContext->nShuntRemaining =*/ nShuntCount;
			strcpy(pContext->szLanguage, szLaunchLanguage);
			strcpy(pContext->szReportFile, szLaunchReportFile);
			strcpy(pContext->szRunningName, szRunningName);

			// Compute offsets for the MPQs and modules from array sizes
			pContext->dwMPQNamesOffset = sizeof(MPQDRAFTPATCHCONTEXT);
			pContext->dwModulesOffset = pContext->dwMPQNamesOffset
				+ nPatchMPQs * MPQDRAFT_MAX_PATH;
	
			// Copy the MPQ paths
			LPSTR lpszMPQPath = (LPSTR)pContext + pContext->dwMPQNamesOffset;
			for (DWORD iMPQ = 0; iMPQ < nPatchMPQs; iMPQ++, lpszMPQPath += MPQDRAFT_MAX_PATH)
			{
				strncpy(lpszMPQPath, lplpszMPQNames[iMPQ], MPQDRAFT_MAX_PATH);
				lpszMPQPath[MPQDRAFT_MAX_PATH - 1] = '\0';
			}

			// Copy the modules
			MPQDRAFTPLUGINMODULE *lpModules = (MPQDRAFTPLUGINMODULE *)((UINT_PTR)pContext 
				+ pContext->dwModulesOffset);
			for (DWORD iModule = 0; iModule < nAuxModules; iModule++)
				memcpy(&lpModules[iModule], &lpAuxModules[iModule], sizeof(MPQDRAFTPLUGINMODULE));

			// Done! (I think)
			*ppContext = pContext;

			return TRUE;

		}

		// Clean up on failure
		CloseHandle(rhContext);
		CloseHandle(rhRunning);
		rhRunning = NULL;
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

MPQDRAFTPATCHCONTEXT *OpenContextHandle(IN HANDLE hContext)
{
	assert(hContext);	// NULL if invalid

	return (MPQDRAFTPATCHCONTEXT *)MapViewOfFile(hContext, FILE_MAP_WRITE, 0, 0, 0);
}

void CloseContext(IN HANDLE hContext, IN MPQDRAFTPATCHCONTEXT *lpContext)
{
	assert(hContext);
	assert(lpContext);

	UnmapViewOfFile(lpContext);

	CloseHandle(hContext);
}

void WaitForContextClose()
{
	// This is an evil but effective hack to wait for patching completion. We give a HANDLE to the event to every process that's waited for, and these are closed when the process closes. Internally, the objects that HANDLEs refer to are reference-counted, based on the number of open HANDLEs. So we're going to sit here and wait until the reference count reaches 0, at which point we won't be able to open it by its name anymore. It used to be the section's, which every process the game starts holds, so a helper of the game's that ran on after it kept MPQDraft waiting.
	char szRunningName[CONTEXT_NAME_LENGTH + 16] = "";
	sprintf(szRunningName, "%s_RUNNING", szOwnContextName);

	HANDLE hRunning = OpenEventA(SYNCHRONIZE, FALSE, szRunningName);
	while (hRunning)
	{
		// It's still there. The patch is still going. Close the handle and wait a bit before trying again.
		CloseHandle(hRunning);

		Sleep(1000);

		hRunning = OpenEventA(SYNCHRONIZE, FALSE, szRunningName);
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
	// These first 10 parameters are nothing other than the parameters passed to CreateProcess, and used for just that.
	IN LPCSTR lpszApplicationName,
	IN OUT LPSTR lpszCommandLine,

	IN OPTIONAL LPSECURITY_ATTRIBUTES lpProcessAttributes,
	IN OPTIONAL LPSECURITY_ATTRIBUTES lpThreadAttributes,

	IN BOOL bInheritHandles,
	IN DWORD dwCreationFlags,
	IN OPTIONAL LPVOID lpszEnvironment,
	IN OPTIONAL LPCSTR lpszCurrentDirectory,

	IN LPSTARTUPINFO lpStartupInfo,
	OUT LPPROCESS_INFORMATION lpProcessInformation,

	// The patch context to use
	IN HANDLE hPatchContext,
	IN OPTIONAL HANDLE hRunning,

	// Shunt counting remaining, or 0 if not using shunting
	IN OPTIONAL DWORD nShuntRemaining,

	// Where the new process is among those of this patch, as MPQDRAFTPATCHERDATA has it
	IN DWORD nProcessDepth,
	IN DWORD nEarlierTargets,
	IN LPCSTR lpszParentPath,

	// The MPQDraftDLL patching function - don't make this CPP include the MPQDraftDLL header
	IN LPPATCHERENTRYPOINT pfnEntryPoint,

	OUT OPTIONAL DWORD *lpdwFailedAt
)
{
	assert(hPatchContext);
	assert(pfnEntryPoint);

	memset(lpProcessInformation, 0, sizeof(*lpProcessInformation));
	DWORD dwFailedAt = PATCH_FAILED_AT_START;

	// First, create the target process. Use the supplied parameters, but create it suspended so that we can inject into it. If the caller doesn't want it suspended, we'll resume it later.
	if (!CreateProcess(lpszApplicationName, 
		lpszCommandLine, lpProcessAttributes, lpThreadAttributes, bInheritHandles, dwCreationFlags | CREATE_SUSPENDED, lpszEnvironment, lpszCurrentDirectory, lpStartupInfo, lpProcessInformation))
	{
		if (lpdwFailedAt)
			*lpdwFailedAt = dwFailedAt;
		return FALSE;
	}

	// Our loader is 32-bit code, so a 64-bit process can't be patched
	DWORD dwError = ERROR_SUCCESS;
	if (Is64BitProcess(lpProcessInformation->hProcess))
	{
		if (nProcessDepth > 0)
		{
			// A patched game started it, such as a helper program of its own. It runs as it is, as it would without MPQDraft.
			if (!(dwCreationFlags & CREATE_SUSPENDED))
				ResumeThread(lpProcessInformation->hThread);
			return TRUE;
		}

		// It's the program we were asked to start, where there's then nothing we can do
		dwFailedAt = PATCH_FAILED_64_BIT;
		dwError = ERROR_BAD_EXE_FORMAT;
	}

	// Next, inject the context into the process
	HANDLE hChildContext;

	HANDLE hChildRunning = NULL;

	if (dwFailedAt != PATCH_FAILED_64_BIT && DuplicatePatchContextInChild(lpProcessInformation->hProcess, hPatchContext, hChildContext)
		&& (!hRunning || DuplicateHandle(GetCurrentProcess(), hRunning, lpProcessInformation->hProcess, &hChildRunning, 0, FALSE, DUPLICATE_SAME_ACCESS)))
	{
		// Set up the data to pass to the patcher
		MPQDRAFTPATCHERDATA patcherData;

		patcherData.hPatchContext = hChildContext;
		patcherData.hRunning = hChildRunning;
		patcherData.nShuntRemaining = nShuntRemaining;
		patcherData.nProcessDepth = nProcessDepth;
		patcherData.nEarlierTargets = nEarlierTargets;
		strncpy(patcherData.szParentPath, lpszParentPath ? lpszParentPath : "", sizeof(patcherData.szParentPath));
		patcherData.szParentPath[sizeof(patcherData.szParentPath) - 1] = '\0';

		// Then inject the DLL
		if (InjectDLLIntoProcessV3(lpProcessInformation->hProcess, lpProcessInformation->hThread, NULL, pfnEntryPoint, &patcherData, sizeof(patcherData)))
		{
			// Patching is done. What we do next depends on what the caller wants - specifically, whether the process is to be created suspended
			if (!(dwCreationFlags & CREATE_SUSPENDED))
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
