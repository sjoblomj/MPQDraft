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
#include "core/PatcherLimits.h"

// The MPQDraft patcher forms an additional layer of patching outside of the patcher in QInjectDLL. It adds on all the features necessary to do the patching MPQDraft requires, as opposed to merely providing basic patching services.

// Data and functions related to the patch context

// One thing that's worth noting is the meaning of the target path and the shunt count. Both the target path and shunting system are parts of the solution to one problem: how to determine which process is the one we want to patch, so that we don't load MPQs and plugins in every single process we happen to get injected into. There are two reasons this is not straightforward: first, games like Diablo II and Warcraft III have SecuROM wrapper executables which are executed every time the game is run. The purpose of these is to display a splash screen, wrap creation of the actual game executable, and then display an error message if the game fails to decrypt from CD-ROM; if this fails, the game executable will not be able to execute, and simply fails to start. As the stub is a different file than the game executable, the target path tells us which is the one we want to patch.
// However, I observed even stranger behavior from one game: Diablo. For reasons unknown (I never did investigate, but I wouldn't be surprised if it was also related to DRM), when the Diablo executable is first run, it would spawn a second copy of the same executable, and then exit. This is what the shunt system is for: it tells the patcher how many times the target path should be executed before the patcher executes. E.g. 0 means it should execute the first time, 1 means it should skip the first execution, etc.

// The structure that holds all the configuration information to perform an MPQDraft patch operation. One context will be created for each patching operation, and shared by all processes participating in the patch. This structure is the constant part of the patch context. After the constant part come the MPQ and module names, which are char(MPQDRAFT_MAX_PATH) and sizeof(MPQDRAFTPLUGINMODULE) sized, respectively. None of it is written after it's created. The shunt count remaining is not contained here, as it is something specific to each process, and cannot be shared.
struct MPQDRAFTPATCHCONTEXT
{
	DWORD dwSize;	// Size of this structure (as it's now variable)
	DWORD dwFlags;		// Patcher flags, constant (maybe)

	char szTargetPath[MPQDRAFT_MAX_PATH];	// Constant
	DWORD nShuntCount;	// Constant

	char szMPQDraftDir[MPQDRAFT_MAX_PATH];	// Constant, only logged

	// To save size, we won't hard-code the numbers here. We'll let the 
	// initial patcher allocate memory for them, and just give us the offsets
	// to the arrays. Each entry in any of the arrays will be MPQDRAFT_MAX_PATH
	// chars.
	DWORD nPatchMPQs;	// Constant
	DWORD nModules;	// Constant

	DWORD dwMPQNamesOffset;	// MPQs to load, constant
	DWORD dwModulesOffset;	// Plugin module array, constant

	// Modules must have been already extracted to files on disk by the caller, so we need only to pass the paths to the modules to the patch target.

	// The language plugins are told in the game, as the request gave it, or empty for the Windows display language. Constant.
	char szLanguage[16];

	// The file that collects what plugins report in the game, as the request named it, or empty if nothing collects it. Constant.
	char szReportFile[MPQDRAFT_MAX_PATH];

	// The folder the game's processes write their debug logs to, as the request named it, or empty for none. Constant.
	char szDebugLogFolder[MPQDRAFT_MAX_PATH];

	// The name of the event that MPQDraft waits for, which the game's processes hold. See WaitForContextClose. Constant.
	char szRunningName[64];
};

// Creates a patch context for a new patching session. This function is not to be used when creating a new process in an existing patching session (e.g. from inside a patched process).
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
	// The language plugins are told, or NULL or empty for the Windows display language, and the file that collects the game's reports, or NULL or empty for none. Checked by the caller.
	IN OPTIONAL LPCSTR lpszLanguage,
	IN OPTIONAL LPCSTR lpszReportFile,
	// The folder for the game's debug logs, or NULL or empty for none
	IN OPTIONAL LPCSTR lpszDebugLogFolder,

	// The memory mapped file HANDLE for the patch context
	OUT HANDLE &rhContext,
	// The patch context itself
	OUT MPQDRAFTPATCHCONTEXT **ppContext,
	// The event the game's processes hold while they run, to pass to the first one. See WaitForContextClose.
	OUT HANDLE &rhRunning
);

// This is a little bit misleading of a name. All it does is inject the patch context handle into the child process, so that it can access it.
BOOL DuplicatePatchContextInChild(
	// The child process to inject the handles into
	IN HANDLE hChildProcess,
	// The patch context in this process
	IN HANDLE hCurrentContext,
	// The patch context HANDLE in the child process
	OUT HANDLE &rhChildContext
);

// Opens the patch context by mapping the injected HANDLE into the address space, to read only, as nothing writes it once it's made. This is used inside patched processes. The context comes from the same build of MPQDraft, which injected this DLL, so it's trusted as to its layout, but it's checked once here, so that what's used of it stays inside it: its counts are within the patcher's limits, and its arrays and strings within its size. Returns NULL on failure, or if the check fails.
const MPQDRAFTPATCHCONTEXT *OpenContextHandle(IN HANDLE hContext);
// Closes everything associated with the patch context - the HANDLE to the context mapping, and the mapping itself.
void CloseContext(IN HANDLE hContext, IN const MPQDRAFTPATCHCONTEXT *lpContext);
// Waits for the game to end: for every process of the game's program, and every one started before the game, such as a launcher, that began with us to close, so that we can return to the caller (MPQDraft itself). Other programs the game starts, such as a helper that runs on after it, aren't waited for. Each process that's waited for holds the event CreatePatchContext made, by the name in the context's szRunningName, and the caller must have closed its own handle to it.
void WaitForContextClose(IN LPCSTR lpszRunningName);

// Data and functions relating to the patching operation itself

// The data passed to a patched process. Contains the information needed by the patcher to determine what to do with the process - how to access the patch context, and the number of shunts remaining for this level of the process tree.
struct MPQDRAFTPATCHERDATA
{
	HANDLE hPatchContext;
	// The event that keeps MPQDraft waiting, or NULL if the process that started this one doesn't hold it. See WaitForContextClose.
	HANDLE hRunning;

	DWORD nShuntRemaining;

	// How many patched processes there are between the one that began the patch and this one: 0 for the first process
	DWORD nProcessDepth;
	// How many of those were the patch target, so had the MPQs and plugins loaded
	DWORD nEarlierTargets;
	// The program of the patched process that started this one, or empty for the first process
	char szParentPath[MPQDRAFT_MAX_PATH];
};

// Whether the patcher was given data it can use in a new process: an MPQDRAFTPATCHERDATA of this DLL's size, with a patch section. Release builds have no asserts, so this is checked for real.
BOOL IsValidPatcherData(IN LPCVOID lpData, IN DWORD nDataSize);

// The common function called to patch a process by either of the two paths. As the two methods only differ by how the patch context is created, creation of the patch context must be done before this function is called to actually do the patching, either through CreatePatchContext or the patch context for the current process.
// A process of a 64-bit program that a patched game starts, such as a helper of its own, can't be patched, and is left to run as it is, which counts as success.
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

	IN LPSTARTUPINFOA lpStartupInfo,
	OUT LPPROCESS_INFORMATION lpProcessInformation,

	// The patch context to use
	IN HANDLE hPatchContext,
	// The event that keeps MPQDraft waiting, to pass on, or NULL
	IN OPTIONAL HANDLE hRunning,

	// Shunt counting remaining, or 0 if not using shunting
	IN OPTIONAL DWORD nShuntRemaining,

	// Where the new process is among those of this patch, as MPQDRAFTPATCHERDATA has it
	IN DWORD nProcessDepth,
	IN DWORD nEarlierTargets,
	IN LPCSTR lpszParentPath,

	// The MPQDraftDLL patching function - don't make this CPP include the MPQDraftDLL header
	IN LPPATCHERENTRYPOINT pfnEntryPoint,

	// If it fails, how far it got: one of PATCH_FAILED_*. The error is left for GetLastError.
	OUT OPTIONAL DWORD *lpdwFailedAt = NULL
);

// Where CreateAndPatchProcess failed
#define PATCH_FAILED_AT_START 1		// The program couldn't be started
#define PATCH_FAILED_64_BIT 2		// It's a 64-bit program, started by MPQDraft itself, which can't be patched
#define PATCH_FAILED_AT_INJECTION 3	// It was started, but the patcher couldn't be put in it

#endif
