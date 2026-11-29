/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// MPQDraftDLL.cpp : The game side of the patcher DLL: setting up in each new process of the game,
// and closing down. The parts are listed in GameState.h.

#include "dll/GameState.h"

PROCESSPATCH g_patch;

// Skywing's function to gather debug information when a crash occurs

// Bootstrap variables
HMODULE hMPQDraftDLL = NULL; // The MPQDraft DLL itself, constant

CRITICAL_SECTION g_csDataLock;	// Protects writable global data
CRITICAL_SECTION g_csHookLock;	// Held while a plugin's hook is added. See the hooks plugins make, below.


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

			// Validate that we have a valid DLL handle before proceeding
			if (!hInstDLL)
			{
				QDebugWriteEntry("DllMain: Invalid DLL handle");
				return FALSE;
			}

			//_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_CHECK_ALWAYS_DF | _CRTDBG_CHECK_CRT_DF | _CRTDBG_LEAK_CHECK_DF);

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

			// When the process exits, the DLLs loaded before this one, such as the game's own, are unloaded after it, and can still call the hooks in their imports. So the locks stay, as Windows frees everything anyway.
			if (!lpvReserved)
			{
				DeleteCriticalSection(&g_csDataLock);
				DeleteCriticalSection(&g_csHookLock);
			}

			break;
	}

	return TRUE;
}

// Initializes the MPQDraft patch for this process. This function will be called directly from the injection code after DLL_PROCESS_ATTACH has already been called.
extern "C" BOOL WINAPI MPQDraftInitialize(IN MPQDRAFTPATCHERDATA *pData, IN DWORD nDataSize)
{
	// The data comes from whoever injected us, which may be another version of MPQDraft. Release builds have no asserts, so this is checked for real; FALSE makes the loader end the process.
	if (!IsValidPatcherData(pData, nDataSize))
		return FALSE;


#ifdef _DEBUG
	// This is a feature I've used plenty to debug the patching system. If you hold down shift and control while this process is starting up, it will ask you if you want to break into the debugger. If you attach to the process with a debugger then, it will throw a breakpoint exception before most of the patching code gets executed.
	if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) && (GetAsyncKeyState(VK_CONTROL) & 0x8000))
	{
		if (MessageBoxA(NULL, "MPQDraft debugging feature enabled. Do you wish to break for debugger?", "MPQDraft", MB_YESNO) == IDYES)
			DebugBreak();
	}
#endif

	// Initialize the data that couldn't be assigned in declaration
	ZeroMemory(g_mpqs.hOpenPatchMPQs, MAX_PATCH_MPQS * sizeof(HANDLE));

	ZeroMemory(g_plugins.pPlugins, sizeof(g_plugins.pPlugins));
	ZeroMemory(g_plugins.hPluginModules, MAX_MPQDRAFT_PLUGINS * sizeof(HMODULE));

	// Map the patch context so that we can begin patching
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

	// Validate and load the data in the patch context, if necessary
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

	// Patch any functions we need to intercept, including the Storm functions and some Windows function
	bRetVal = PatchFunctions();
	QDebugWriteEntry("MPQDraftInitialize : PatchFunctions returned %d", bRetVal);

	if (!bRetVal)
	{
		FatalGameError("The game does not appear to use MPQs, so the MPQs of the mod can't be loaded in it.");
		g_patch.bHideFailureMessage = TRUE;

		return FALSE;
	}

	// Load our MPQs now, before the plugins and any of the game's code, so plugins can read them when they start. Every DLL's DllMain, Storm's included, has been called by now. Without Storm, they're loaded when the game loads it.
	if (g_patch.bLoadMPQs && g_storm.bWatchStorm)
	{
		EnterCriticalSection(&g_csDataLock);
		bRetVal = LoadPatchMPQs();
		LeaveCriticalSection(&g_csDataLock);
		QDebugWriteEntry("MPQDraftInitialize : LoadPatchMPQs returned %d", bRetVal);

		if (!bRetVal)
		{
			ShowPatchMPQError();
			g_patch.bHideFailureMessage = TRUE;

			return FALSE;
		}
	}

	if (g_patch.bLoadPlugins)
	{
		// If we're supposed to load modules in this process, notify the plugin server and load the plugins
		MPQDRAFTPLUGINMODULE *lpModules = (MPQDRAFTPLUGINMODULE *)((LPBYTE)g_patch.lpPatchContext + g_patch.lpPatchContext->dwModulesOffset);

		g_plugins.PluginServer.SetModules(lpModules, g_patch.lpPatchContext->nModules);

		BOOL bStoppedByPlugin = FALSE;
		EnterCriticalSection(&g_csDataLock);
		g_mpqs.bLoadingPlugins = TRUE;
		LeaveCriticalSection(&g_csDataLock);
		bRetVal = LoadPlugins(&bStoppedByPlugin);
		EnterCriticalSection(&g_csDataLock);
		g_mpqs.bLoadingPlugins = FALSE;
		// From now on, the plugins are told of MPQs opening and closing
		g_mpqs.bTellMPQChanges = TRUE;
		LeaveCriticalSection(&g_csDataLock);
		QDebugWriteEntry("MPQDraftInitialize : LoadPlugins returned %d, stopped by plugin %d", bRetVal, bStoppedByPlugin);

		if (!bRetVal)
		{
			// A new-style plugin that stops the game tells the user why itself, so whoever started the game is only told that one did
			if (bStoppedByPlugin)
				WriteGameNote(GAME_NOTE_STOPPED);
			else
				FatalGameError(g_plugins.pluginLoadError);
			g_patch.bHideFailureMessage = TRUE;

			return FALSE;
		}

		WatchForGameWindow();
	}

	// Whoever started the game is told that it got this far, rather than left to guess from how long the game ran. MPQs that wait for Storm aren't loaded yet, so that's told when they are.
	if (g_patch.bIsThisPatchTarget && !(g_patch.bLoadMPQs && !g_storm.bWatchStorm))
		WriteGameNote(GAME_NOTE_PATCHED);

	return TRUE;
}

// Validates and loads the data in the patch context, as well as initializes some variables based on the data in the context
BOOL LoadContext()
{
	QDebugWriteEntry("LoadContext()");

	// Log the general stuff
	QDebugWriteEntry("LoadContext : Context flags 0x%lX, %lu MPQs, %lu modules",
		g_patch.lpPatchContext->dwFlags, g_patch.lpPatchContext->nPatchMPQs, g_patch.lpPatchContext->nModules);
	QDebugWriteEntry("LoadContext : Patch target path \"%s\", MPQDraft directory \"%s\"", g_patch.lpPatchContext->szTargetPath, g_patch.lpPatchContext->szMPQDraftDir);

	// Log the MPQs to load
	for (DWORD iCurMPQ = 0; iCurMPQ < g_patch.lpPatchContext->nPatchMPQs; iCurMPQ++)
	{
		LPCSTR lpszPatchMPQ = (LPCSTR)g_patch.lpPatchContext +
			g_patch.lpPatchContext->dwMPQNamesOffset + iCurMPQ * MPQDRAFT_MAX_PATH;
		QDebugWriteEntry("LoadContext : MPQ slot %lu path \"%s\"", iCurMPQ, lpszPatchMPQ);
	}

	// Log the plugins to load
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

	// Determine whether this is the desired patch target, as well as whether we should load MPQs or plugins in this process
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

// Whether this process runs the game's program. The executable module is compared to the module of the one we want, which is loaded if its path is written the way Windows wrote it, and otherwise the two files are: the target may have been given by its short name, through a junction, or from a subst drive.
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

// Determines whether this is the process we want to patch, based on several different settings
BOOL IsPatchTarget()
{
	QDebugWriteEntry("IsPatchTarget()");

	// If we don't support spawning, we don't need to worry about patch targets
	if (g_patch.bNoSpawning)
		return TRUE;

	if (!g_patch.bIsTargetProgram)
		return FALSE;

	// This is the correct executable. However, we still don't want to activate if we still need to shunt. Only activate if shunt count or shunts remaining is 0
	QDebugWriteEntry("IsPatchTarget : Shunt count: %lu, shunts remaining: %lu",
		g_patch.lpPatchContext->nShuntCount, g_patch.nShuntRemaining);

	return (g_patch.lpPatchContext->nShuntCount == 0 || g_patch.nShuntRemaining == 0);
}

// Does everything relating to patching the functions, from locating the modules and functions to patch, then patching all modules imported by the host process
BOOL PatchFunctions()
{
	QDebugWriteEntry("PatchFunctions()");

	BOOL bRetVal;

	// If we're supposed to load our MPQs, or plugins that may want to know which MPQs are open, locate storm and get the addresses of the functions we want to patch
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

	// Get the module handle for the executable and patch the imports of everything beneath it recursively
	HMODULE hHostProcess = GetModuleHandleA(NULL);
	QDebugWriteEntry("PatchFunctions : GetModuleHandle returned %p", hHostProcess);

	bRetVal = PatchModuleFunctions(hHostProcess);
	QDebugWriteEntry("PatchFunctions : PatchModuleFunctions returned %d", bRetVal);

	return bRetVal;
}

// Determines which module is Storm, including which file name it has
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

// Determine whether we have a Warcraft III or Diablo II Storm.dll. These two can be differentiated because all observed versions of Storm other than in Diablo II load at the base address 0x15000000, while the Diablo II loads at a higher address I don't recall off the top of my head.
BOOL GetStormVersion()
{
	QDebugWriteEntry("GetStormVersion()");

	assert(g_storm.hStormDLL);

	// Sort through the Portable Executable header to determine the preferred load address
	PIMAGE_DOS_HEADER pDosHeader = (PIMAGE_DOS_HEADER)g_storm.hStormDLL;
	// Pass up the DOS header to get to the Win32 (PE) header
	PIMAGE_NT_HEADERS pNTHeader = (PIMAGE_NT_HEADERS)
		((LPBYTE)pDosHeader + pDosHeader->e_lfanew);

	assert(pNTHeader);

	QDebugWriteEntry("GetStormVersion : Storm base address 0x%lX", pNTHeader->OptionalHeader.ImageBase);

	if (pNTHeader->OptionalHeader.ImageBase != 0x15000000)
	{
		// It's a crappy D2 Storm
		g_storm.nLoadFileEx2Ord = 0x122;
	}

	return TRUE;
}

// Get the pointers for all of the Storm functions we will or might want to patch
BOOL GetFunctionPointers()
{
	QDebugWriteEntry("GetFunctionPointers()");

	g_storm.SFileOpenArchive = FunctionCast<SFileOpenArchivePtr>(GetProcAddress(g_storm.hStormDLL, (LPCSTR)nOpenArchiveOrd));
	g_storm.SFileCloseArchive = FunctionCast<SFileCloseArchivePtr>(GetProcAddress(g_storm.hStormDLL, (LPCSTR)nCloseArchiveOrd));

	g_storm.SFileOpenFileEx = FunctionCast<SFileOpenFileExPtr>(GetProcAddress(g_storm.hStormDLL, (LPCSTR)nOpenFileExOrd));

	g_storm.SFileGetFileSize = FunctionCast<SFileGetFileSizePtr>(GetProcAddress(g_storm.hStormDLL, (LPCSTR)nGetFileSizeOrd));
	g_storm.SFileReadFile = FunctionCast<SFileReadFilePtr>(GetProcAddress(g_storm.hStormDLL, (LPCSTR)nReadFileOrd));
	g_storm.SFileCloseFile = FunctionCast<SFileCloseFilePtr>(GetProcAddress(g_storm.hStormDLL, (LPCSTR)nCloseFileOrd));

	g_storm.SFileLoadFileEx = FunctionCast<SFileLoadFileExPtr>(GetProcAddress(g_storm.hStormDLL, (LPCSTR)nLoadFileExOrd));
	g_storm.SFileLoadFileEx2 = FunctionCast<SFileLoadFileEx2Ptr>(GetProcAddress(g_storm.hStormDLL, (LPCSTR)g_storm.nLoadFileEx2Ord));

	g_storm.SFileOpenFileAsArchive = FunctionCast<SFileOpenFileAsArchivePtr>(GetProcAddress(g_storm.hStormDLL, (LPCSTR)nOpenFileAsArchiveOrd));
	g_storm.SFileOpenPathAsArchive = FunctionCast<SFileOpenPathAsArchivePtr>(GetProcAddress(g_storm.hStormDLL, (LPCSTR)nOpenPathAsArchiveOrd));

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileOpenArchive);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileCloseArchive);

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileOpenFileEx);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p, %p, %p for reading files", g_storm.SFileGetFileSize, g_storm.SFileReadFile, g_storm.SFileCloseFile);

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileLoadFileEx);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileLoadFileEx2);

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileOpenFileAsArchive);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", g_storm.SFileOpenPathAsArchive);

	// Fail if we couldn't get the mandatory functions
	if (!g_storm.SFileOpenArchive || !g_storm.SFileCloseArchive || !g_storm.SFileOpenFileEx)
		return FALSE;

	return TRUE;
}

// Patches all the functions we want in a given module and modules it imports
BOOL PatchModuleFunctions(IN HMODULE hModule)
{
	QDebugWriteEntry("PatchModuleFunctions(%p)", hModule);

	assert(hModule);

	// Get the addresses of the Kernel32 functions we're going to patch. We have to use GetProcAddress because simply referencing the functions would give us the address of the functions in our own import table, not the true addresses of the functions, which is what we need.
	hKernel32 = GetModuleHandleA("Kernel32");
	QDebugWriteEntry("PatchModuleFunctions : GetModuleHandle returned %p", hKernel32);
	if (hKernel32 == NULL)
		return FALSE;

	FARPROC fnLoadLibraryA = GetProcAddress(hKernel32, "LoadLibraryA"),
		fnLoadLibraryW = GetProcAddress(hKernel32, "LoadLibraryW"),
		fnLoadLibraryExA = GetProcAddress(hKernel32, "LoadLibraryExA"),
		fnLoadLibraryExW = GetProcAddress(hKernel32, "LoadLibraryExW"),
		fnGetProcAddress = GetProcAddress(hKernel32, "GetProcAddress"),
		fnCreateProcessA = GetProcAddress(hKernel32, "CreateProcessA"),
		fnExitProcess = GetProcAddress(hKernel32, "ExitProcess");

	if (!fnLoadLibraryA || !fnLoadLibraryW || !fnLoadLibraryExA || !fnLoadLibraryExW || !fnGetProcAddress || !fnCreateProcessA || !fnExitProcess)
		return FALSE;

	// We'll always patch the functions in Kernel32, because we need to handle those functions regardless of whether we are loading any MPQs or plugins in this context; e.g. we need to patch CreateProcess so that we can inject into the next process in the shunting chain. All of them go in in one pass over the modules, as each pass reads every import table of every module in the process.
	IMPORTHOOKLIST list = {};
	AddImportHook(list, hKernel32, "LoadLibraryA", fnLoadLibraryA, FunctionCast<FARPROC>(PatchLoadLibraryA));
	AddImportHook(list, hKernel32, "LoadLibraryW", fnLoadLibraryW, FunctionCast<FARPROC>(PatchLoadLibraryW));
	AddImportHook(list, hKernel32, "LoadLibraryExA", fnLoadLibraryExA, FunctionCast<FARPROC>(PatchLoadLibraryExA));
	AddImportHook(list, hKernel32, "LoadLibraryExW", fnLoadLibraryExW, FunctionCast<FARPROC>(PatchLoadLibraryExW));
	AddImportHook(list, hKernel32, "GetProcAddress", fnGetProcAddress, FunctionCast<FARPROC>(PatchGetProcAddress));
	AddImportHook(list, hKernel32, "ExitProcess", fnExitProcess, FunctionCast<FARPROC>(PatchExitProcess));

	if (!g_patch.bNoSpawning)
		AddImportHook(list, hKernel32, "CreateProcessA", fnCreateProcessA, FunctionCast<FARPROC>(PatchCreateProcessA));

	if (g_storm.bWatchStorm)
	{
		// If we're watching Storm in this process, patch the Storm functions
		AddImportHook(list, g_storm.hStormDLL, "g_storm.SFileOpenArchive", FunctionCast<FARPROC>(g_storm.SFileOpenArchive), FunctionCast<FARPROC>(PatchOpenArchive));
		AddImportHook(list, g_storm.hStormDLL, "g_storm.SFileCloseArchive", FunctionCast<FARPROC>(g_storm.SFileCloseArchive), FunctionCast<FARPROC>(PatchCloseArchive));

		// Patch extended redirect functions if that's what the caller wants to do
		if (g_patch.bRedirectReads)
		{
			AddImportHook(list, g_storm.hStormDLL, "g_storm.SFileOpenFileEx", FunctionCast<FARPROC>(g_storm.SFileOpenFileEx), FunctionCast<FARPROC>(PatchOpenFileEx));
			AddImportHook(list, g_storm.hStormDLL, "g_storm.SFileLoadFileEx", FunctionCast<FARPROC>(g_storm.SFileLoadFileEx), FunctionCast<FARPROC>(PatchLoadFileEx));
			AddImportHook(list, g_storm.hStormDLL, "g_storm.SFileLoadFileEx2", FunctionCast<FARPROC>(g_storm.SFileLoadFileEx2), FunctionCast<FARPROC>(PatchLoadFileEx2));
		}

		// These two are hooked either way, as they open archives. Their hooks only redirect with extended redirection.
		AddImportHook(list, g_storm.hStormDLL, "g_storm.SFileOpenPathAsArchive", FunctionCast<FARPROC>(g_storm.SFileOpenPathAsArchive), FunctionCast<FARPROC>(PatchOpenPathAsArchive));
		AddImportHook(list, g_storm.hStormDLL, "g_storm.SFileOpenFileAsArchive", FunctionCast<FARPROC>(g_storm.SFileOpenFileAsArchive), FunctionCast<FARPROC>(PatchOpenFileAsArchive));
	}

	// A DLL loaded after the plugins may be the one that shows the game's window
	if (bWatchWindows)
		AddWindowHooks(list);

	PatchImportHooks(hModule, list, "PatchModuleFunctions");

	// And the hooks plugins have made, which go above ours
	ApplyPluginHooks();

	return TRUE;
}

// Closes everything down, when MPQDraft's DLL is unloaded while the process goes on, or after a fatal error. Not when the process exits: see DllMain.
BOOL MPQDraftTerminate()
{
	QDebugWriteEntry("MPQDraftTerminate()");

	// The plugins aren't cleaned up, due to various evilness involving DLL unload order. See PatchExitProcess.
	EnterCriticalSection(&g_csDataLock);
	UnloadPatchMPQs();
	// The patch context closes below, so the hooks can't load the patch MPQs again from it. From now on they only pass the game's calls on to Storm.
	g_patch.bLoadMPQs = FALSE;
	g_mpqs.bTellMPQChanges = FALSE;
	g_mpqs.pendingNotices.clear();
	LeaveCriticalSection(&g_csDataLock);

	// Close the patch context
	if (g_patch.hPatchContext && g_patch.lpPatchContext)
	{
		CloseContext(g_patch.hPatchContext, g_patch.lpPatchContext);

		g_patch.hPatchContext = NULL;
		g_patch.lpPatchContext = NULL;
	}

	return TRUE;
}

// Terminates the current process after some major error that preempts further running of the process
void MPQDraftAbort()
{
	QDebugWriteEntry("MPQDraftAbort()");

	MPQDraftTerminate();

	// Random number for the error code
	ExitProcess(0x93);
}
