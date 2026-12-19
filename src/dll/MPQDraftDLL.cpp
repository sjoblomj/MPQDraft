/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// MPQDraftDLL.cpp : The game side of the patcher DLL: setting up in each new process of the game,
// and closing down. The parts are listed in GameState.h.

#include "dll/GameState.h"

PROCESSPATCH g_patch;

HMODULE hMPQDraftDLL = NULL;

CRITICAL_SECTION g_csDataLock;	// Protects writable global data. See GameState.h for the order of the locks.
CRITICAL_SECTION g_csHookLock;	// Held while a plugin's hook is added. See PluginHooks.cpp.

void (*g_pfnLockRuleBroken)(IN LPCSTR lpszFunction, IN BOOL bHeld) = NULL;

BOOL ThisThreadHoldsDataLock()
{
	return g_csDataLock.OwningThread == (HANDLE)(ULONG_PTR)GetCurrentThreadId();
}

// One of the rules in GameState.h was broken
static void LockRuleBroken(IN LPCSTR lpszFunction, IN BOOL bHeld)
{
	QDebugWriteEntry("%s : Called %s g_csDataLock, against its rule", lpszFunction, bHeld ? "with" : "without");
	if (g_pfnLockRuleBroken)
		g_pfnLockRuleBroken(lpszFunction, bHeld);
}

void RequireDataLock(IN LPCSTR lpszFunction)
{
	if (!ThisThreadHoldsDataLock())
		LockRuleBroken(lpszFunction, FALSE);
}

void RequireNoDataLock(IN LPCSTR lpszFunction)
{
	if (ThisThreadHoldsDataLock())
		LockRuleBroken(lpszFunction, TRUE);
}


static BOOL IsTargetProgram();


// The file name without its folder
LPCSTR BaseName(IN LPCSTR lpszPath)
{
	LPCSTR lpszSlash = strrchr(lpszPath, '\\');
	return lpszSlash ? lpszSlash + 1 : lpszPath;
}


LPTOP_LEVEL_EXCEPTION_FILTER pfnPreviousCrashFilter = NULL;

BOOL APIENTRY DllMain(IN HANDLE hInstDLL, IN DWORD fdwReason, IN LPVOID lpvReserved)
{
	QDebugWriteEntry("DllMain(%p, 0x%lX, %p)", hInstDLL, fdwReason, lpvReserved);

	switch (fdwReason)
	{
		case DLL_PROCESS_ATTACH:
		{
			hMPQDraftDLL = (HMODULE)hInstDLL;

			if (!hInstDLL)
			{
				QDebugWriteEntry("DllMain: Invalid DLL handle");
				return FALSE;
			}


			// Since Windows Vista this can't raise an exception, and before that only when out of memory
			InitializeCriticalSection(&g_csDataLock);
			InitializeCriticalSection(&g_csHookLock);

			// Nothing here needs to know of threads, and each notice would be a call under the loader lock
			DisableThreadLibraryCalls((HMODULE)hInstDLL);

			break;
		}

		case DLL_PROCESS_DETACH:
			QDebugWriteEntry("DllMain : DLL_PROCESS_DETACH, process %lu", GetCurrentProcessId());

			// When the process exits, Storm may have been unloaded already, and Windows has ended the other threads wherever they were, maybe holding our lock. So nothing is closed, and no lock taken: the patch MPQs stay open for the game's own DLLs that are unloaded after this one, and Windows frees everything. From now on, the hooks only pass the game's calls on to Storm. See PatchExitProcess.
			if (lpvReserved)
			{
				g_patch.bLoadMPQs = FALSE;
				g_mpqs.bTellMPQChanges = FALSE;
			}
			else
				MPQDraftTerminate();

			QDebugCloseLogFile();

			// The DLLs unloaded after this one can still call the hooks in their imports, so the locks stay
			if (!lpvReserved)
			{
				DeleteCriticalSection(&g_csDataLock);
				DeleteCriticalSection(&g_csHookLock);
			}

			break;
	}

	return TRUE;
}

// Patches this process. Called by the injected loader, after DllMain.
extern "C" BOOL WINAPI MPQDraftInitialize(IN MPQDRAFTPATCHERDATA *pData, IN DWORD nDataSize)
{
	// The data may come from another version of MPQDraft. FALSE makes the loader end the process.
	if (!IsValidPatcherData(pData, nDataSize))
		return FALSE;


#ifdef _DEBUG
	// For debugging the patcher: holding down Shift and Control as the process starts asks whether to break into a debugger, which can be attached while it asks, before most of the patching
	if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) && (GetAsyncKeyState(VK_CONTROL) & 0x8000))
	{
		if (MessageBoxA(NULL, "MPQDraft debugging feature enabled. Do you wish to break for debugger?", "MPQDraft", MB_YESNO) == IDYES)
			DebugBreak();
	}
#endif

	g_patch.lpPatchContext = OpenContextHandle(pData->hPatchContext);
	if (!g_patch.lpPatchContext)
		return FALSE;

	// The debug log, if whoever started the game asked for one. Without a log file, nothing is logged, which mustn't stop the game.
	char szDebugLogFolder[sizeof(g_patch.lpPatchContext->szDebugLogFolder)];
	memcpy(szDebugLogFolder, g_patch.lpPatchContext->szDebugLogFolder, sizeof(szDebugLogFolder));
	szDebugLogFolder[sizeof(szDebugLogFolder) - 1] = '\0';
	if (szDebugLogFolder[0])
		QDebugOpenLogFileIn(szDebugLogFolder, "MPQDraft Patcher", NULL, 0);
	QDebugWriteEntry("MPQDraftInitialize(%p (%p), %lu): process %lu, context %p", pData, pData->hPatchContext, nDataSize, GetCurrentProcessId(), g_patch.lpPatchContext);

	g_patch.hPatchContext = pData->hPatchContext;

	g_patch.hRunning = pData->hRunning;
	g_patch.nShuntRemaining = pData->nShuntRemaining;
	g_patch.nProcessDepth = pData->nProcessDepth;
	g_patch.nEarlierTargets = pData->nEarlierTargets;
	memcpy(g_patch.szParentPath, pData->szParentPath, sizeof(g_patch.szParentPath));
	g_patch.szParentPath[sizeof(g_patch.szParentPath) - 1] = '\0';

	BOOL bRetVal = LoadContext();
	QDebugWriteEntry("MPQDraftInitialize : LoadContext returned %d", bRetVal);

	if (!bRetVal)
		return FALSE;

	// MPQDraft waits for the game's processes, and those started before the game, such as a launcher, which hasn't started it yet. Not for other programs the game starts, such as a helper that may run on after the game. Such a helper doesn't pass the event on, so if it starts the game again, the game takes it up by name, while MPQDraft is still waiting.
	if (!g_patch.bIsTargetProgram && g_patch.nEarlierTargets > 0)
	{
		if (g_patch.hRunning)
			CloseHandle(g_patch.hRunning);
		g_patch.hRunning = NULL;
	}
	else if (!g_patch.hRunning && g_patch.lpPatchContext->szRunningName[0])
		g_patch.hRunning = OpenEventA(SYNCHRONIZE, FALSE, g_patch.lpPatchContext->szRunningName);
	QDebugWriteEntry("MPQDraftInitialize : Game's program %d, keeps MPQDraft waiting %d", g_patch.bIsTargetProgram, g_patch.hRunning != NULL);

	// Only in the game: a launcher or another program it starts keeps its own crash handling. See GameCrashFilter.
	if (g_patch.bIsThisPatchTarget)
		pfnPreviousCrashFilter = SetUnhandledExceptionFilter(GameCrashFilter);

	bRetVal = PatchFunctions();
	QDebugWriteEntry("MPQDraftInitialize : PatchFunctions returned %d", bRetVal);

	if (!bRetVal)
	{
		FatalGameError("The game does not appear to use MPQs, so the MPQs of the mod can't be loaded in it.");

		return FALSE;
	}

	// Before the plugins and any of the game's code, so plugins can read them when they start. Every DLL's DllMain, Storm's included, has been called by now. Without Storm, they're loaded when the game loads it.
	if (g_patch.bLoadMPQs && g_storm.bWatchStorm)
	{
		CDataLock lock;
		bRetVal = LoadPatchMPQs();
		lock.Release();
		QDebugWriteEntry("MPQDraftInitialize : LoadPatchMPQs returned %d", bRetVal);

		if (!bRetVal)
		{
			ShowPatchMPQError();

			return FALSE;
		}
	}

	if (g_patch.bLoadPlugins)
	{
		MPQDRAFTPLUGINMODULE *lpModules = (MPQDRAFTPLUGINMODULE *)((LPBYTE)g_patch.lpPatchContext + g_patch.lpPatchContext->dwModulesOffset);

		g_plugins.PluginServer.SetModules(lpModules, g_patch.lpPatchContext->nModules);

		BOOL bStoppedByPlugin = FALSE;
		{
			CDataLock lock;
			g_mpqs.bLoadingPlugins = TRUE;
		}
		bRetVal = LoadPlugins(&bStoppedByPlugin);
		{
			CDataLock lock;
			g_mpqs.bLoadingPlugins = FALSE;
			// From now on, the plugins are told of MPQs opening and closing
			g_mpqs.bTellMPQChanges = TRUE;
		}
		QDebugWriteEntry("MPQDraftInitialize : LoadPlugins returned %d, stopped by plugin %d", bRetVal, bStoppedByPlugin);

		if (!bRetVal)
		{
			// A new-style plugin that stops the game tells the user why itself, so whoever started the game is only told that one did
			if (bStoppedByPlugin)
				WriteGameNote(GAME_NOTE_STOPPED);
			else
				FatalGameError(g_plugins.pluginLoadError);

			return FALSE;
		}
	}

	// Whoever started the game is told that it got this far, rather than left to guess from how long the game ran. MPQs that wait for Storm aren't loaded yet, so that's told when they are.
	if (g_patch.bIsThisPatchTarget && !(g_patch.bLoadMPQs && !g_storm.bWatchStorm))
		WriteGameNote(GAME_NOTE_PATCHED);

	return TRUE;
}

// Works out what this process does from the patch context
BOOL LoadContext()
{
	QDebugWriteEntry("LoadContext()");

	QDebugWriteEntry("LoadContext : Context flags 0x%lX, %lu MPQs, %lu modules",
		g_patch.lpPatchContext->dwFlags, g_patch.lpPatchContext->nPatchMPQs, g_patch.lpPatchContext->nModules);
	QDebugWriteEntry("LoadContext : Patch target path \"%s\", MPQDraft directory \"%s\"", g_patch.lpPatchContext->szTargetPath, g_patch.lpPatchContext->szMPQDraftDir);

	for (DWORD iCurMPQ = 0; iCurMPQ < g_patch.lpPatchContext->nPatchMPQs; iCurMPQ++)
	{
		LPCSTR lpszPatchMPQ = (LPCSTR)g_patch.lpPatchContext +
			g_patch.lpPatchContext->dwMPQNamesOffset + iCurMPQ * MPQDRAFT_MAX_PATH;
		QDebugWriteEntry("LoadContext : MPQ slot %lu path \"%s\"", iCurMPQ, lpszPatchMPQ);
	}

	MPQDRAFTPLUGINMODULE *pModules = (MPQDRAFTPLUGINMODULE *)
		((LPBYTE)g_patch.lpPatchContext + g_patch.lpPatchContext->dwModulesOffset);
	for (DWORD iCurModule = 0; iCurModule < g_patch.lpPatchContext->nModules; iCurModule++)
	{
		QDebugWriteEntry("LoadContext : Module slot %lu plugin ID 0x%lX, module ID 0x%lX, path \"%s\", execute %d",
			iCurModule, pModules[iCurModule].dwComponentID,
			pModules[iCurModule].dwModuleID,
			pModules[iCurModule].szModuleFileName,
			pModules[iCurModule].bExecute);
	}

	memcpy(g_patch.szReportFile, g_patch.lpPatchContext->szReportFile, sizeof(g_patch.szReportFile));
	g_patch.szReportFile[sizeof(g_patch.szReportFile) - 1] = '\0';
	g_patch.bNoSpawning = (g_patch.lpPatchContext->dwFlags & MPQD_NO_SPAWNING) ? TRUE : FALSE;

	g_patch.bIsTargetProgram = IsTargetProgram();
	BOOL bIsPatchTarget = IsPatchTarget();
	g_patch.bIsThisPatchTarget = bIsPatchTarget;
	QDebugWriteEntry("LoadContext : IsPatchTarget returned %d", bIsPatchTarget);

	if (bIsPatchTarget && g_patch.lpPatchContext->nPatchMPQs)
		g_patch.bLoadMPQs = TRUE;

	if (bIsPatchTarget && g_patch.lpPatchContext->nModules)
		g_patch.bLoadPlugins = TRUE;

	return TRUE;
}

// Which file a handle is of, as its volume and its index there
static BOOL GetFileIdentity(IN HANDLE hFile, OUT BY_HANDLE_FILE_INFORMATION &info)
{
	if (hFile == INVALID_HANDLE_VALUE)
		return FALSE;
	const BOOL bRetVal = GetFileInformationByHandle(hFile, &info);
	CloseHandle(hFile);
	return bRetVal;
}

// Whether this process runs the game's program. If the path isn't written the way Windows wrote it, the files are compared: the target may have been given by its short name, through a junction, or from a subst drive.
static BOOL IsTargetProgram()
{
	LPCSTR lpszTarget = g_patch.lpPatchContext->szTargetPath;
	if (GetModuleHandleA(NULL) == GetModuleHandleA(lpszTarget))
		return TRUE;

	WCHAR szSelf[MAX_PATH + 1];
	const DWORD nSelf = GetModuleFileNameW(NULL, szSelf, MAX_PATH + 1);
	if (!nSelf || nSelf > MAX_PATH)
		return FALSE;

	const DWORD dwShare = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
	BY_HANDLE_FILE_INFORMATION self, target;
	if (!GetFileIdentity(CreateFileW(szSelf, 0, dwShare, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL), self)
		|| !GetFileIdentity(CreateFileA(lpszTarget, 0, dwShare, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL), target))
		return FALSE;
	return self.dwVolumeSerialNumber == target.dwVolumeSerialNumber
		&& self.nFileIndexHigh == target.nFileIndexHigh && self.nFileIndexLow == target.nFileIndexLow;
}

// Whether this is the process to patch (see Patcher.h)
BOOL IsPatchTarget()
{
	QDebugWriteEntry("IsPatchTarget()");

	// Then it's the first process, whichever it is
	if (g_patch.bNoSpawning)
		return TRUE;

	if (!g_patch.bIsTargetProgram)
		return FALSE;

	QDebugWriteEntry("IsPatchTarget : Shunt count: %lu, shunts remaining: %lu",
		g_patch.lpPatchContext->nShuntCount, g_patch.nShuntRemaining);

	return (g_patch.lpPatchContext->nShuntCount == 0 || g_patch.nShuntRemaining == 0);
}

// Finds the functions to hook, and hooks them in every module
BOOL PatchFunctions()
{
	QDebugWriteEntry("PatchFunctions()");

	BOOL bRetVal;

	// Plugins may want to know which MPQs are open
	if (g_patch.bLoadMPQs || g_patch.bLoadPlugins)
	{
		bRetVal = LocateStorm();
		QDebugWriteEntry("PatchFunctions : LocateStorm returned %d", bRetVal);

		if (bRetVal)
		{
			bRetVal = GetFunctionPointers();
			QDebugWriteEntry("PatchFunctions : GetFunctionPointers returned %d", bRetVal);
		}

		// A Storm without the functions we need can't load our MPQs. Plugins can do without it, and are then told no MPQs are open.
		if (!bRetVal && g_storm.hStormDLL && g_patch.bLoadMPQs)
			return FALSE;

		// Without Storm, the game may still load it later, which LocateLateStorm watches for
		g_storm.bStormPending = !g_storm.hStormDLL;
		g_storm.bWatchStorm = bRetVal;
		g_patch.bRedirectReads = g_patch.bLoadMPQs && (g_patch.lpPatchContext->dwFlags & MPQD_EXTENDED_REDIR);
	}

	HMODULE hHostProcess = GetModuleHandleA(NULL);
	QDebugWriteEntry("PatchFunctions : GetModuleHandle returned %p", hHostProcess);

	bRetVal = PatchModuleFunctions(hHostProcess);
	QDebugWriteEntry("PatchFunctions : PatchModuleFunctions returned %d", bRetVal);

	return bRetVal;
}

// Finds which module is Storm, if any is loaded
BOOL LocateStorm()
{
	QDebugWriteEntry("LocateStorm()");

	for (DWORD iCurName = 0; lpszStormNames[iCurName]; iCurName++)
	{
		g_storm.hStormDLL = GetModuleHandleA(lpszStormNames[iCurName]);
		QDebugWriteEntry("LocateStorm : GetModuleHandle returned %p for \"%s\"", g_storm.hStormDLL, lpszStormNames[iCurName]);

		if (g_storm.hStormDLL)
		{
			g_storm.lpszStormName = lpszStormNames[iCurName];

			return TRUE;
		}
	}

	return FALSE;
}

// One of Storm's functions: by name in Diablo's Storm, which has them, and by ordinal in later ones, which have only those
static FARPROC StormFunction(IN BOOL bByName, IN LPCSTR lpszName, IN DWORD nOrdinal)
{
	return GetProcAddress(g_storm.hStormDLL, bByName ? lpszName : (LPCSTR)(ULONG_PTR)nOrdinal);
}

// Finds Storm's functions
BOOL GetFunctionPointers()
{
	QDebugWriteEntry("GetFunctionPointers()");

	// A Storm with names has other ordinals, which may be other functions there, so it's gone by names only
	const BOOL bByName = GetProcAddress(g_storm.hStormDLL, "SFileOpenArchive") != NULL;
	QDebugWriteEntry("GetFunctionPointers : Storm has names %d", bByName);

	g_storm.SFileOpenArchive = FunctionCast<SFileOpenArchivePtr>(StormFunction(bByName, "SFileOpenArchive", nOpenArchiveOrd));
	g_storm.SFileCloseArchive = FunctionCast<SFileCloseArchivePtr>(StormFunction(bByName, "SFileCloseArchive", nCloseArchiveOrd));

	g_storm.SFileOpenFile = FunctionCast<SFileOpenFilePtr>(StormFunction(bByName, "SFileOpenFile", nOpenFileOrd));
	g_storm.SFileOpenFileEx = FunctionCast<SFileOpenFileExPtr>(StormFunction(bByName, "SFileOpenFileEx", nOpenFileExOrd));

	g_storm.SFileGetFileSize = FunctionCast<SFileGetFileSizePtr>(StormFunction(bByName, "SFileGetFileSize", nGetFileSizeOrd));
	g_storm.SFileReadFile = FunctionCast<SFileReadFilePtr>(StormFunction(bByName, "SFileReadFile", nReadFileOrd));
	g_storm.SFileCloseFile = FunctionCast<SFileCloseFilePtr>(StormFunction(bByName, "SFileCloseFile", nCloseFileOrd));

	g_storm.SFileLoadFileEx = FunctionCast<SFileLoadFileExPtr>(StormFunction(bByName, "SFileLoadFileEx", nLoadFileExOrd));
	g_storm.SFileLoadFileEx2 = FunctionCast<SFileLoadFileEx2Ptr>(StormFunction(bByName, "SFileLoadFileEx2", g_storm.nLoadFileEx2Ord));

	g_storm.SFileOpenFileAsArchive = FunctionCast<SFileOpenFileAsArchivePtr>(StormFunction(bByName, "SFileOpenFileAsArchive", nOpenFileAsArchiveOrd));
	g_storm.SFileOpenPathAsArchive = FunctionCast<SFileOpenPathAsArchivePtr>(StormFunction(bByName, "SFileOpenPathAsArchive", nOpenPathAsArchiveOrd));

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileOpenArchive);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileCloseArchive);

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p, %p", g_storm.SFileOpenFile, g_storm.SFileOpenFileEx);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p, %p, %p for reading files", g_storm.SFileGetFileSize, g_storm.SFileReadFile, g_storm.SFileCloseFile);

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileLoadFileEx);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileLoadFileEx2);

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileOpenFileAsArchive);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileOpenPathAsArchive);

	if (!g_storm.SFileOpenArchive || !g_storm.SFileCloseArchive || !g_storm.SFileOpenFileEx)
		return FALSE;

	return TRUE;
}

// Puts our hooks in a module and the modules it imports
BOOL PatchModuleFunctions(IN HMODULE hModule)
{
	QDebugWriteEntry("PatchModuleFunctions(%p)", hModule);

	assert(hModule);

	// With GetProcAddress, as naming the functions here would give what our own import table has for them
	if (!FindKernelFunctions())
		return FALSE;

	// Kernel32's are hooked in every process, such as CreateProcess to inject into the next one. All go in in one pass, as each pass reads every import table in the process.
	IMPORTHOOKLIST list = {};
	AddOwnHooks(list);

	PatchImportHooks(hModule, list, "PatchModuleFunctions");

	// And the hooks plugins have made, which go above ours
	ApplyPluginHooks();

	return TRUE;
}

// Closes everything down, when the DLL is unloaded while the process goes on, or after a fatal error. Not when the process exits: see DllMain.
BOOL MPQDraftTerminate()
{
	QDebugWriteEntry("MPQDraftTerminate()");

	// The plugins are never unloaded: see PatchExitProcess
	CDataLock lock;
	UnloadPatchMPQs();
	// The patch context closes below, so the hooks can't load the patch MPQs again from it. From now on they only pass the game's calls on to Storm.
	g_patch.bLoadMPQs = FALSE;
	g_mpqs.bTellMPQChanges = FALSE;
	g_mpqs.pendingNotices.clear();
	lock.Release();

	if (g_patch.hPatchContext && g_patch.lpPatchContext)
	{
		CloseContext(g_patch.hPatchContext, g_patch.lpPatchContext);

		g_patch.hPatchContext = NULL;
		g_patch.lpPatchContext = NULL;
	}

	return TRUE;
}

// Ends the process after an error it can't go on from
void MPQDraftAbort()
{
	QDebugWriteEntry("MPQDraftAbort()");

	MPQDraftTerminate();

	// An arbitrary exit code
	ExitProcess(0x93);
}
