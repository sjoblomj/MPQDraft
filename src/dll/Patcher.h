/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#if !defined(PATCHER_H)
#define PATCHER_H

#include <windows.h>
#include "core/MPQDraftPlugin.h"
#include "common/QInjectDLL.h"
#include "core/PatcherApi.h"
#include "core/PatcherLimits.h"

// Patcher.h : The patch context, which every process of a patched game shares, and starting a process with the patcher in it

// Data and functions related to the patch context

// How the patcher tells which process to patch, rather than loading MPQs and plugins into every process it gets into:
// - The target path, as some games start through another program. Diablo II and Warcraft III have SecuROM wrappers, which show a splash screen, start the actual game, and show an error if it can't be decrypted from the CD.
// - The shunt count, as Diablo, for unknown reasons, starts a second copy of its own executable when it's run, and exits. It's how many times the target path is started before the process to patch: 0 patches the first, 1 the second, and so on.

// The constant part of a patch, made once and shared by all its processes. It's followed by the MPQ names, MPQDRAFT_MAX_PATH chars each, and the modules. The shunts remaining aren't here, as they differ between the processes.
struct MPQDRAFTPATCHCONTEXT
{
	DWORD dwSize;	// Of all of it, with the arrays
	DWORD dwFlags;

	char szTargetPath[MPQDRAFT_MAX_PATH];
	DWORD nShuntCount;

	char szMPQDraftDir[MPQDRAFT_MAX_PATH];	// Only logged

	// The arrays after this structure, by their offsets from its start
	DWORD nPatchMPQs;
	DWORD nModules;

	DWORD dwMPQNamesOffset;
	DWORD dwModulesOffset;

	// The modules are files on disk already, which the caller has extracted

	// The language plugins are told in the game, or empty for the Windows display language
	char szLanguage[16];

	// The file that collects what plugins report in the game, or empty if nothing collects it
	char szReportFile[MPQDRAFT_MAX_PATH];

	// The folder the game's processes write their debug logs to, or empty for none
	char szDebugLogFolder[MPQDRAFT_MAX_PATH];

	// The name of the event that MPQDraft waits for, which the game's processes hold. See WaitForContextClose.
	char szRunningName[64];
};

// A patch context, as the process that created it has it
struct OWNPATCHCONTEXT
{
	// The memory mapped file that holds it, and the context itself
	HANDLE hContext = NULL;
	MPQDRAFTPATCHCONTEXT *lpContext = NULL;
	// The event the game's processes hold while they run, to pass to the first one. See WaitForContextClose.
	HANDLE hRunning = NULL;
};

// Creates the patch context for a request, which the caller has checked. Only for a new patch, not for a new process in an existing one. lpszMPQDraftDir is the folder of the program that began it.
BOOL CreatePatchContext(IN const MPQDRAFTPATCHREQUEST &request, IN LPCSTR lpszMPQDraftDir, OUT OWNPATCHCONTEXT &context);

// Gives a child process a handle to the patch context
BOOL DuplicatePatchContextInChild(
	IN HANDLE hChildProcess,
	IN HANDLE hCurrentContext,
	OUT HANDLE &rhChildContext
);

// Maps the patch context, to read only, in a patched process. It comes from the same build of MPQDraft, so its layout is trusted, but its counts, arrays and strings are checked here to stay inside it. Returns NULL if it can't be mapped or fails the check.
const MPQDRAFTPATCHCONTEXT *OpenContextHandle(IN HANDLE hContext);
// Closes the mapping and its handle
void CloseContext(IN HANDLE hContext, IN const MPQDRAFTPATCHCONTEXT *lpContext);
// Waits for the game to end: for every process of the game's program, and every one started before it, such as a launcher. Other programs the game starts, such as a helper that runs on after it, aren't waited for. Each process that's waited for holds the event by this name, which CreatePatchContext made, and the caller must have closed its own handle to it.
void WaitForContextClose(IN LPCSTR lpszRunningName);


// What the patcher is told in a new process
struct MPQDRAFTPATCHERDATA
{
	HANDLE hPatchContext = NULL;
	// The event that keeps MPQDraft waiting, or NULL if the process that started this one doesn't hold it. See WaitForContextClose.
	HANDLE hRunning = NULL;

	DWORD nShuntRemaining = 0;

	// How many patched processes there are between the one that began the patch and this one: 0 for the first process
	DWORD nProcessDepth = 0;
	// How many of those were the patch target, so had the MPQs and plugins loaded
	DWORD nEarlierTargets = 0;
	// The program of the patched process that started this one, or empty for the first process
	char szParentPath[MPQDRAFT_MAX_PATH] = "";
};

// Whether the patcher was given data it can use in a new process: an MPQDRAFTPATCHERDATA of this DLL's size, with a patch section
BOOL IsValidPatcherData(IN LPCVOID lpData, IN DWORD nDataSize);

// What to start, as CreateProcess's parameters
struct NEWPROCESS
{
	LPCSTR lpszApplicationName = NULL;
	LPSTR lpszCommandLine = NULL;
	LPSECURITY_ATTRIBUTES lpProcessAttributes = NULL;
	LPSECURITY_ATTRIBUTES lpThreadAttributes = NULL;
	BOOL bInheritHandles = FALSE;
	DWORD dwCreationFlags = 0;
	LPVOID lpEnvironment = NULL;
	LPCSTR lpszCurrentDirectory = NULL;
	LPSTARTUPINFOA lpStartupInfo = NULL;
	// With MPQD_NO_SPAWNING: only put the patcher in it if it runs the same program as this process, as a game that restarts itself does, and otherwise leave it to run as it is
	BOOL bOnlyThisProgram = FALSE;
};

// Starts a process and puts the patcher in it.
// A process of a 64-bit program that a patched game starts, such as a helper of its own, can't be patched, and is left to run as it is, which counts as success. So is one of another program with bOnlyThisProgram.
BOOL CreateAndPatchProcess(
	IN const NEWPROCESS &process,
	// What the new process's patcher is told, with the handles as they are in this process
	IN const MPQDRAFTPATCHERDATA &patcherData,
	// MPQDraftInitialize
	IN LPPATCHERENTRYPOINT pfnEntryPoint,
	OUT LPPROCESS_INFORMATION lpProcessInformation,
	// If it fails, how far it got: one of PATCH_FAILED_*. The error is left for GetLastError.
	OUT OPTIONAL DWORD *lpdwFailedAt = NULL
);

// Whether two open files are the same one, whatever paths they were opened by. FALSE if either is INVALID_HANDLE_VALUE. Closes both.
BOOL AreSameFile(IN HANDLE hFile1, IN HANDLE hFile2);
// Opens a program's file for AreSameFile, which needs no right to read it
HANDLE OpenForIdentity(IN LPCWSTR lpszPath);

// Where CreateAndPatchProcess failed
#define PATCH_FAILED_AT_START 1		// The program couldn't be started
#define PATCH_FAILED_64_BIT 2		// It's a 64-bit program, started by MPQDraft itself, which can't be patched
#define PATCH_FAILED_AT_INJECTION 3	// It was started, but the patcher couldn't be put in it

#endif
