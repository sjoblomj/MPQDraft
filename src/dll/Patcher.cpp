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

// With MPQDraft's process ID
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

	DWORD dwContextSize = sizeof(MPQDRAFTPATCHCONTEXT) 
		+ nPatchMPQs * MPQDRAFT_MAX_PATH
		+ nModules * sizeof(MPQDRAFTPLUGINMODULE);

	char szContextName[CONTEXT_NAME_LENGTH] = "";
	sprintf(szContextName, szSectionName, GetCurrentProcessId());

	// A game keeps its section for as long as it runs, so one from an earlier run, started by a process that had the ID this one has now, may still have our name. CreateFileMapping then opens that one, which the game is still using and may be too small, so another name is used.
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
		MPQDRAFTPATCHCONTEXT *pContext = (MPQDRAFTPATCHCONTEXT *)MapViewOfFile(context.hContext, FILE_MAP_WRITE, 0, 0, 0);

		if (pContext)
		{
			ZeroMemory(pContext, dwContextSize);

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

			pContext->dwMPQNamesOffset = sizeof(MPQDRAFTPATCHCONTEXT);
			pContext->dwModulesOffset = pContext->dwMPQNamesOffset
				+ nPatchMPQs * MPQDRAFT_MAX_PATH;
	
			LPSTR lpszMPQPath = (LPSTR)pContext + pContext->dwMPQNamesOffset;
			for (DWORD iMPQ = 0; iMPQ < nPatchMPQs; iMPQ++, lpszMPQPath += MPQDRAFT_MAX_PATH)
			{
				strncpy(lpszMPQPath, request.lplpszMPQs[iMPQ], MPQDRAFT_MAX_PATH);
				lpszMPQPath[MPQDRAFT_MAX_PATH - 1] = '\0';
			}

			MPQDRAFTPLUGINMODULE *lpModules = (MPQDRAFTPLUGINMODULE *)((UINT_PTR)pContext 
				+ pContext->dwModulesOffset);
			for (DWORD iModule = 0; iModule < nModules; iModule++)
				memcpy(&lpModules[iModule], &request.lpModules[iModule], sizeof(MPQDRAFTPLUGINMODULE));

			context.lpContext = pContext;
			return TRUE;
		}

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
	assert(hChildProcess);
	assert(hCurrentContext);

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
	assert(hContext);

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
	// An evil but effective hack. Every process that's waited for has a handle to the event, which Windows closes when the process ends, and the event goes with the last of them. So the game has ended once the event can't be opened by its name.
	HANDLE hRunning = OpenEventA(SYNCHRONIZE, FALSE, lpszRunningName);
	while (hRunning)
	{
		CloseHandle(hRunning);

		Sleep(1000);

		hRunning = OpenEventA(SYNCHRONIZE, FALSE, lpszRunningName);
	}

}

// Whether the process runs a 64-bit program. On 64-bit Windows, every 32-bit process, as this one, runs under WOW64, and no 64-bit one does.
static BOOL Is64BitProcess(IN HANDLE hProcess)
{
	BOOL bSelfUnderWow64 = FALSE, bUnderWow64 = FALSE;
	if (!IsWow64Process(GetCurrentProcess(), &bSelfUnderWow64) || !bSelfUnderWow64)
		return FALSE;	// A 32-bit Windows has no 64-bit programs

	return IsWow64Process(hProcess, &bUnderWow64) && !bUnderWow64;
}

HANDLE OpenForIdentity(IN LPCWSTR lpszPath)
{
	return CreateFileW(lpszPath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
}

// Which file a handle is of, as its volume and its index there. Closes the handle.
static BOOL GetFileIdentity(IN HANDLE hFile, OUT BY_HANDLE_FILE_INFORMATION &info)
{
	if (hFile == INVALID_HANDLE_VALUE)
		return FALSE;
	const BOOL bRetVal = GetFileInformationByHandle(hFile, &info);
	CloseHandle(hFile);
	return bRetVal;
}

BOOL AreSameFile(IN HANDLE hFile1, IN HANDLE hFile2)
{
	BY_HANDLE_FILE_INFORMATION info1, info2;
	const BOOL bGot1 = GetFileIdentity(hFile1, info1);
	const BOOL bGot2 = GetFileIdentity(hFile2, info2);
	return bGot1 && bGot2 && info1.dwVolumeSerialNumber == info2.dwVolumeSerialNumber
		&& info1.nFileIndexHigh == info2.nFileIndexHigh && info1.nFileIndexLow == info2.nFileIndexLow;
}

// Whether a process runs the same program as this one. Windows is asked, as what CreateProcess was given can name a program in many ways.
static BOOL RunsThisProgram(IN HANDLE hProcess)
{
	// Looked up, as it's new in Windows Vista, and the DLL wouldn't load without it. There, no process counts as this program.
	typedef BOOL (WINAPI *QUERYIMAGENAMEPTR)(HANDLE, DWORD, LPWSTR, PDWORD);
	const QUERYIMAGENAMEPTR pfnQueryImageName = (QUERYIMAGENAMEPTR)(LPVOID)GetProcAddress(GetModuleHandleA("Kernel32"), "QueryFullProcessImageNameW");
	if (!pfnQueryImageName)
		return FALSE;

	WCHAR szThis[MAX_PATH + 1], szOther[MAX_PATH + 1];
	DWORD nThis = MAX_PATH + 1, nOther = MAX_PATH + 1;
	if (!pfnQueryImageName(GetCurrentProcess(), 0, szThis, &nThis) || !pfnQueryImageName(hProcess, 0, szOther, &nOther))
	{
		QDebugWriteEntry("RunsThisProgram : QueryFullProcessImageName failed, error %lu", GetLastError());
		return FALSE;
	}
	return AreSameFile(OpenForIdentity(szThis), OpenForIdentity(szOther));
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

	// Suspended, so that we can inject into it. It's resumed below if the caller doesn't want it suspended.
	if (!CreateProcessA(process.lpszApplicationName, process.lpszCommandLine, process.lpProcessAttributes, process.lpThreadAttributes,
		process.bInheritHandles, process.dwCreationFlags | CREATE_SUSPENDED, process.lpEnvironment, process.lpszCurrentDirectory,
		process.lpStartupInfo, lpProcessInformation))
	{
		if (lpdwFailedAt)
			*lpdwFailedAt = dwFailedAt;
		return FALSE;
	}

	if (process.bOnlyThisProgram && !RunsThisProgram(lpProcessInformation->hProcess))
	{
		QDebugWriteEntry("CreateAndPatchProcess : Process %lu runs another program, and is left as it is", lpProcessInformation->dwProcessId);
		if (!(process.dwCreationFlags & CREATE_SUSPENDED))
			ResumeThread(lpProcessInformation->hThread);
		return TRUE;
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

	MPQDRAFTPATCHERDATA childData = patcherData;
	childData.hPatchContext = childData.hRunning = NULL;

	if (dwFailedAt != PATCH_FAILED_64_BIT && DuplicatePatchContextInChild(lpProcessInformation->hProcess, patcherData.hPatchContext, childData.hPatchContext)
		&& (!patcherData.hRunning || DuplicateHandle(GetCurrentProcess(), patcherData.hRunning, lpProcessInformation->hProcess, &childData.hRunning, 0, FALSE, DUPLICATE_SAME_ACCESS)))
	{
		if (InjectDLLIntoProcessV3(lpProcessInformation->hProcess, lpProcessInformation->hThread, NULL, pfnEntryPoint, &childData, sizeof(childData)))
		{
			if (!(process.dwCreationFlags & CREATE_SUSPENDED))
				ResumeThread(lpProcessInformation->hThread);

			return TRUE;
		}
	}

	// Clean up the process, and leave the caller with the error that stopped us, and no handles to close a second time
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
