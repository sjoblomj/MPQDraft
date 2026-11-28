/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// MPQDraftDLL.cpp : The game side of the patcher DLL: setting up in each new process of the game,
// and closing down. The parts are listed in GameState.h.

#include "dll/GameState.h"

// Skywing's function to gather debug information when a crash occurs

// Bootstrap variables
HMODULE hMPQDraftDLL = NULL; // The MPQDraft DLL itself, constant

CRITICAL_SECTION g_csDataLock;	// Protects writable global data
CRITICAL_SECTION g_csHookLock;	// Held while a plugin's hook is added. See the hooks plugins make, below.

// Global MPQDraft variables
// The patch context, constant until MPQDraftTerminate closes it, after which it's NULL. The hooks don't read it, as they can still be called then.
HANDLE hPatchContext = NULL;
MPQDRAFTPATCHCONTEXT *lpPatchContext = NULL;
// Whether the game is patched in this process only, from the context's MPQD_NO_SPAWNING. Set up as the process starts, then constant.
BOOL bNoSpawning = FALSE;

DWORD nShuntRemaining;	// *Constant
// Where this process is among those of the patch, as MPQDRAFTPATCHERDATA has it, and whether it's the patch target itself. Set up as the process starts, then constant.
DWORD nProcessDepth = 0;
DWORD nEarlierTargets = 0;
char szParentPath[MPQDRAFT_MAX_PATH] = "";
BOOL bIsThisPatchTarget = FALSE;
// Whether this process runs the game's program, patched or not yet, as with a shunt count. Set up as the process starts, then constant.
BOOL bIsTargetProgram = FALSE;
// The event that keeps MPQDraft waiting while the game runs, or NULL if this process doesn't keep it waiting. See WaitForContextClose. Set up as the process starts, then constant.
HANDLE hRunning = NULL;
static BOOL IsTargetProgram();

// What operations should be done in this process
BOOL bLoadMPQs = FALSE; // *Constant
BOOL bLoadPlugins = FALSE; // *Constant
// Whether Storm's archive functions are hooked: always when loading MPQs, and when loading plugins if the host has Storm, so that new-style plugins can be told which MPQs are open
BOOL bWatchStorm = FALSE; // *Set once, when Storm is found
// Whether Storm still has to be found, as it wasn't loaded when the game started, and the game may still load it with LoadLibrary
BOOL bStormPending = FALSE; // Protected by g_csDataLock
// Whether reads that name an archive are sent through the priority chain instead. Only when loading MPQs, as it's there so that ours win.
BOOL bRedirectReads = FALSE; // *Constant

BOOL bHideFailureMessage = FALSE; // *Constant

// The file that collects what the plugins and we ourselves report, copied from the patch context as the process starts, then constant. Empty if nothing collects the reports.
char szReportFile[MPQDRAFT_MAX_PATH] = "";

// The file name without its folder
LPCSTR BaseName(IN LPCSTR lpszPath)
{
	LPCSTR lpszSlash = strrchr(lpszPath, '\\');
	return lpszSlash ? lpszSlash + 1 : lpszPath;
}

// Why LoadPlugins failed, if it wasn't a plugin that stopped the game
std::string pluginLoadError;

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
				bLoadMPQs = FALSE;
				bTellMPQChanges = FALSE;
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

	// Open and write the header for the debug log
	// Without a log file, nothing is logged, which mustn't stop the game
	QDebugOpenLogFile("MPQDraft Patcher", NULL, 0);

	QDebugWriteEntry("MPQDraftInitialize(%p (%p), %lu)", pData, pData->hPatchContext, nDataSize);

#ifdef _DEBUG
	// This is a feature I've used plenty to debug the patching system. If you hold down shift and control while this process is starting up, it will ask you if you want to break into the debugger. If you attach to the process with a debugger then, it will throw a breakpoint exception before most of the patching code gets executed.
	if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) && (GetAsyncKeyState(VK_CONTROL) & 0x8000))
	{
		if (MessageBox(NULL, "MPQDraft debugging feature enabled. Do you wish to break for debugger?", "MPQDraft", MB_YESNO) == IDYES)
			DebugBreak();
	}
#endif

	// Initialize the data that couldn't be assigned in declaration
	ZeroMemory(hOpenPatchMPQs, MAX_PATCH_MPQS * sizeof(HANDLE));

	ZeroMemory(pPlugins, sizeof(pPlugins));
	ZeroMemory(hPluginModules, MAX_MPQDRAFT_PLUGINS * sizeof(HMODULE));

	// Map the patch context so that we can begin patching
	lpPatchContext = OpenContextHandle(pData->hPatchContext);
	QDebugWriteEntry("MPQDraftInitialize : OpenContextHandle returned %p", lpPatchContext);

	if (!lpPatchContext)
		return FALSE;

	hPatchContext = pData->hPatchContext;

	hRunning = pData->hRunning;
	nShuntRemaining = pData->nShuntRemaining;
	nProcessDepth = pData->nProcessDepth;
	nEarlierTargets = pData->nEarlierTargets;
	memcpy(szParentPath, pData->szParentPath, sizeof(szParentPath));
	szParentPath[sizeof(szParentPath) - 1] = '\0';

	// Validate and load the data in the patch context, if necessary
	BOOL bRetVal = LoadContext();
	QDebugWriteEntry("MPQDraftInitialize : LoadContext returned %d", bRetVal);

	if (!bRetVal)
		return FALSE;

	// MPQDraft waits for the game's processes, and those started before the game, such as a launcher, which hasn't started it yet. Not for other programs the game starts, such as a helper that may run on after the game. Such a helper doesn't pass the event on, so if it starts the game again, the game takes it up by name, while MPQDraft is still waiting.
	if (!bIsTargetProgram && nEarlierTargets > 0)
	{
		if (hRunning)
			CloseHandle(hRunning);
		hRunning = NULL;
	}
	else if (!hRunning && lpPatchContext->szRunningName[0])
		hRunning = OpenEventA(SYNCHRONIZE, FALSE, lpPatchContext->szRunningName);
	QDebugWriteEntry("MPQDraftInitialize : Game's program %d, keeps MPQDraft waiting %d", bIsTargetProgram, hRunning != NULL);

	// Only in the game: a launcher or another program it starts keeps its own crash handling. See GameCrashFilter.
	if (bIsThisPatchTarget)
		pfnPreviousCrashFilter = SetUnhandledExceptionFilter(GameCrashFilter);

	// Patch any functions we need to intercept, including the Storm functions and some Windows function
	bRetVal = PatchFunctions();
	QDebugWriteEntry("MPQDraftInitialize : PatchFunctions returned %d", bRetVal);

	if (!bRetVal)
	{
		FatalGameError("The game does not appear to use MPQs, so the MPQs of the mod can't be loaded in it.");
		bHideFailureMessage = TRUE;

		return FALSE;
	}

	// Load our MPQs now, before the plugins and any of the game's code, so plugins can read them when they start. Every DLL's DllMain, Storm's included, has been called by now. Without Storm, they're loaded when the game loads it.
	if (bLoadMPQs && bWatchStorm)
	{
		EnterCriticalSection(&g_csDataLock);
		bRetVal = LoadPatchMPQs();
		LeaveCriticalSection(&g_csDataLock);
		QDebugWriteEntry("MPQDraftInitialize : LoadPatchMPQs returned %d", bRetVal);

		if (!bRetVal)
		{
			ShowPatchMPQError();
			bHideFailureMessage = TRUE;

			return FALSE;
		}
	}

	if (bLoadPlugins)
	{
		// If we're supposed to load modules in this process, notify the plugin server and load the plugins
		MPQDRAFTPLUGINMODULE *lpModules = (MPQDRAFTPLUGINMODULE *)((LPBYTE)lpPatchContext + lpPatchContext->dwModulesOffset);

		PluginServer.SetModules(lpModules, lpPatchContext->nModules);

		BOOL bStoppedByPlugin = FALSE;
		EnterCriticalSection(&g_csDataLock);
		bLoadingPlugins = TRUE;
		LeaveCriticalSection(&g_csDataLock);
		bRetVal = LoadPlugins(&bStoppedByPlugin);
		EnterCriticalSection(&g_csDataLock);
		bLoadingPlugins = FALSE;
		// From now on, the plugins are told of MPQs opening and closing
		bTellMPQChanges = TRUE;
		LeaveCriticalSection(&g_csDataLock);
		QDebugWriteEntry("MPQDraftInitialize : LoadPlugins returned %d, stopped by plugin %d", bRetVal, bStoppedByPlugin);

		if (!bRetVal)
		{
			// A new-style plugin that stops the game tells the user why itself, so whoever started the game is only told that one did
			if (bStoppedByPlugin)
				WriteGameNote(GAME_NOTE_STOPPED);
			else
				FatalGameError(pluginLoadError);
			bHideFailureMessage = TRUE;

			return FALSE;
		}

		WatchForGameWindow();
	}

	// Whoever started the game is told that it got this far, rather than left to guess from how long the game ran. MPQs that wait for Storm aren't loaded yet, so that's told when they are.
	if (bIsThisPatchTarget && !(bLoadMPQs && !bWatchStorm))
		WriteGameNote(GAME_NOTE_PATCHED);

	return TRUE;
}

// Validates and loads the data in the patch context, as well as initializes some variables based on the data in the context
BOOL LoadContext()
{
	QDebugWriteEntry("LoadContext()");

	// Log the general stuff
	QDebugWriteEntry("LoadContext : Context flags 0x%lX, %lu MPQs, %lu modules",
		lpPatchContext->dwFlags, lpPatchContext->nPatchMPQs, lpPatchContext->nModules);
	QDebugWriteEntry("LoadContext : Patch target path \"%s\", MPQDraft directory \"%s\"", lpPatchContext->szTargetPath, lpPatchContext->szMPQDraftDir);

	// Log the MPQs to load
	for (DWORD iCurMPQ = 0; iCurMPQ < lpPatchContext->nPatchMPQs; iCurMPQ++)
	{
		LPCSTR lpszPatchMPQ = (LPCSTR)lpPatchContext +
			lpPatchContext->dwMPQNamesOffset + iCurMPQ * MPQDRAFT_MAX_PATH;
		QDebugWriteEntry("LoadContext : MPQ slot %lu path \"%s\"", iCurMPQ, lpszPatchMPQ);
	}

	// Log the plugins to load
	MPQDRAFTPLUGINMODULE *pModules = (MPQDRAFTPLUGINMODULE *)
		((LPBYTE)lpPatchContext + lpPatchContext->dwModulesOffset);
	for (DWORD iCurModule = 0; iCurModule < lpPatchContext->nModules; iCurModule++)
	{
		QDebugWriteEntry("LoadContext : Module slot %lu plugin ID 0x%lX, module ID 0x%lX, path \"%s\", execute %d",
			iCurModule, pModules[iCurModule].dwComponentID,
			pModules[iCurModule].dwModuleID,
			pModules[iCurModule].szModuleFileName,
			pModules[iCurModule].bExecute);
	}

	memcpy(szReportFile, lpPatchContext->szReportFile, sizeof(szReportFile));
	szReportFile[sizeof(szReportFile) - 1] = '\0';
	bNoSpawning = (lpPatchContext->dwFlags & MPQD_NO_SPAWNING) ? TRUE : FALSE;

	// Determine whether this is the desired patch target, as well as whether we should load MPQs or plugins in this process
	bIsTargetProgram = IsTargetProgram();
	BOOL bIsPatchTarget = IsPatchTarget();
	bIsThisPatchTarget = bIsPatchTarget;
	QDebugWriteEntry("LoadContext : IsPatchTarget returned %d", bIsPatchTarget);

	if (bIsPatchTarget && lpPatchContext->nPatchMPQs)
		bLoadMPQs = TRUE;

	if (bIsPatchTarget && lpPatchContext->nModules)
		bLoadPlugins = TRUE;

	return TRUE;
}

// Whether this process runs the game's program. Get the handle of the executable module and compare it to the module of the one we want. Usually if they're not the same the target module won't even be loaded, but perhaps in some rare circumstances it will be, so it's best to get both and compare the two.
static BOOL IsTargetProgram()
{
	return GetModuleHandle(NULL) == GetModuleHandle(lpPatchContext->szTargetPath);
}

// Determines whether this is the process we want to patch, based on several different settings
BOOL IsPatchTarget()
{
	QDebugWriteEntry("IsPatchTarget()");

	// If we don't support spawning, we don't need to worry about patch targets
	if (bNoSpawning)
		return TRUE;

	if (!bIsTargetProgram)
		return FALSE;

	// This is the correct executable. However, we still don't want to activate if we still need to shunt. Only activate if shunt count or shunts remaining is 0
	QDebugWriteEntry("IsPatchTarget : Shunt count: %lu, shunts remaining: %lu",
		lpPatchContext->nShuntCount, nShuntRemaining);

	return (lpPatchContext->nShuntCount == 0 || nShuntRemaining == 0);
}

// Does everything relating to patching the functions, from locating the modules and functions to patch, then patching all modules imported by the host process
BOOL PatchFunctions()
{
	QDebugWriteEntry("PatchFunctions()");

	BOOL bRetVal;

	// If we're supposed to load our MPQs, or plugins that may want to know which MPQs are open, locate storm and get the addresses of the functions we want to patch
	if (bLoadMPQs || bLoadPlugins)
	{
		bRetVal = LocateStorm();
		QDebugWriteEntry("PatchFunctions : LocateStorm returned %d", bRetVal);

		if (bRetVal)
		{
			bRetVal = GetFunctionPointers();
			QDebugWriteEntry("PatchFunctions : GetFunctionPointers returned %d", bRetVal);
		}

		// A Storm without the functions we need can't load our MPQs. Plugins can do without it, and are then told no MPQs are open.
		if (!bRetVal && hStormDLL && bLoadMPQs)
			return FALSE;

		// Without Storm, the game may still load it later, which LocateLateStorm watches for
		bStormPending = !hStormDLL;
		bWatchStorm = bRetVal;
		bRedirectReads = bLoadMPQs && (lpPatchContext->dwFlags & MPQD_EXTENDED_REDIR);
	}

	// Get the module handle for the executable and patch the imports of everything beneath it recursively
	HMODULE hHostProcess = GetModuleHandle(NULL);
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
		hStormDLL = GetModuleHandle(lpszStormNames[iCurName]);
		QDebugWriteEntry("LocateStorm : GetModuleHandle returned %p for \"%s\"", hStormDLL, lpszStormNames[iCurName]);

		if (hStormDLL)
		{
			lpszStormName = lpszStormNames[iCurName];

			return TRUE;
		}
	}

	return FALSE;
}

// Determine whether we have a Warcraft III or Diablo II Storm.dll. These two can be differentiated because all observed versions of Storm other than in Diablo II load at the base address 0x15000000, while the Diablo II loads at a higher address I don't recall off the top of my head.
BOOL GetStormVersion()
{
	QDebugWriteEntry("GetStormVersion()");

	assert(hStormDLL);

	// Sort through the Portable Executable header to determine the preferred load address
	PIMAGE_DOS_HEADER pDosHeader = (PIMAGE_DOS_HEADER)hStormDLL;
	// Pass up the DOS header to get to the Win32 (PE) header
	PIMAGE_NT_HEADERS pNTHeader = (PIMAGE_NT_HEADERS)
		((LPBYTE)pDosHeader + pDosHeader->e_lfanew);

	assert(pNTHeader);

	QDebugWriteEntry("GetStormVersion : Storm base address 0x%lX", pNTHeader->OptionalHeader.ImageBase);

	if (pNTHeader->OptionalHeader.ImageBase != 0x15000000)
	{
		// It's a crappy D2 Storm
		nLoadFileEx2Ord = 0x122;
	}

	return TRUE;
}

// Get the pointers for all of the Storm functions we will or might want to patch
BOOL GetFunctionPointers()
{
	QDebugWriteEntry("GetFunctionPointers()");

	SFileOpenArchive = FunctionCast<SFileOpenArchivePtr>(GetProcAddress(hStormDLL, (LPCSTR)nOpenArchiveOrd));
	SFileCloseArchive = FunctionCast<SFileCloseArchivePtr>(GetProcAddress(hStormDLL, (LPCSTR)nCloseArchiveOrd));

	SFileOpenFileEx = FunctionCast<SFileOpenFileExPtr>(GetProcAddress(hStormDLL, (LPCSTR)nOpenFileExOrd));

	SFileGetFileSize = FunctionCast<SFileGetFileSizePtr>(GetProcAddress(hStormDLL, (LPCSTR)nGetFileSizeOrd));
	SFileReadFile = FunctionCast<SFileReadFilePtr>(GetProcAddress(hStormDLL, (LPCSTR)nReadFileOrd));
	SFileCloseFile = FunctionCast<SFileCloseFilePtr>(GetProcAddress(hStormDLL, (LPCSTR)nCloseFileOrd));

	SFileLoadFileEx = FunctionCast<SFileLoadFileExPtr>(GetProcAddress(hStormDLL, (LPCSTR)nLoadFileExOrd));
	SFileLoadFileEx2 = FunctionCast<SFileLoadFileEx2Ptr>(GetProcAddress(hStormDLL, (LPCSTR)nLoadFileEx2Ord));

	SFileOpenFileAsArchive = FunctionCast<SFileOpenFileAsArchivePtr>(GetProcAddress(hStormDLL, (LPCSTR)nOpenFileAsArchiveOrd));
	SFileOpenPathAsArchive = FunctionCast<SFileOpenPathAsArchivePtr>(GetProcAddress(hStormDLL, (LPCSTR)nOpenPathAsArchiveOrd));

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", SFileOpenArchive);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", SFileCloseArchive);

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", SFileOpenFileEx);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p, %p, %p for reading files", SFileGetFileSize, SFileReadFile, SFileCloseFile);

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", SFileLoadFileEx);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", SFileLoadFileEx2);

	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", SFileOpenFileAsArchive);
	QDebugWriteEntry("GetFunctionPointers : GetProcAddress returned %p", SFileOpenPathAsArchive);

	// Fail if we couldn't get the mandatory functions
	if (!SFileOpenArchive || !SFileCloseArchive || !SFileOpenFileEx)
		return FALSE;

	return TRUE;
}

// Patches all the functions we want in a given module and modules it imports
BOOL PatchModuleFunctions(IN HMODULE hModule)
{
	QDebugWriteEntry("PatchModuleFunctions(%p)", hModule);

	assert(hModule);

	// Get the addresses of the Kernel32 functions we're going to patch. We have to use GetProcAddress because simply referencing the functions would give us the address of the functions in our own import table, not the true addresses of the functions, which is what we need.
	hKernel32 = GetModuleHandle("Kernel32");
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

	if (!bNoSpawning)
		AddImportHook(list, hKernel32, "CreateProcessA", fnCreateProcessA, FunctionCast<FARPROC>(PatchCreateProcessA));

	if (bWatchStorm)
	{
		// If we're watching Storm in this process, patch the Storm functions
		AddImportHook(list, hStormDLL, "SFileOpenArchive", FunctionCast<FARPROC>(SFileOpenArchive), FunctionCast<FARPROC>(PatchOpenArchive));
		AddImportHook(list, hStormDLL, "SFileCloseArchive", FunctionCast<FARPROC>(SFileCloseArchive), FunctionCast<FARPROC>(PatchCloseArchive));

		// Patch extended redirect functions if that's what the caller wants to do
		if (bRedirectReads)
		{
			AddImportHook(list, hStormDLL, "SFileOpenFileEx", FunctionCast<FARPROC>(SFileOpenFileEx), FunctionCast<FARPROC>(PatchOpenFileEx));
			AddImportHook(list, hStormDLL, "SFileLoadFileEx", FunctionCast<FARPROC>(SFileLoadFileEx), FunctionCast<FARPROC>(PatchLoadFileEx));
			AddImportHook(list, hStormDLL, "SFileLoadFileEx2", FunctionCast<FARPROC>(SFileLoadFileEx2), FunctionCast<FARPROC>(PatchLoadFileEx2));
		}

		// These two are hooked either way, as they open archives. Their hooks only redirect with extended redirection.
		AddImportHook(list, hStormDLL, "SFileOpenPathAsArchive", FunctionCast<FARPROC>(SFileOpenPathAsArchive), FunctionCast<FARPROC>(PatchOpenPathAsArchive));
		AddImportHook(list, hStormDLL, "SFileOpenFileAsArchive", FunctionCast<FARPROC>(SFileOpenFileAsArchive), FunctionCast<FARPROC>(PatchOpenFileAsArchive));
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
	bLoadMPQs = FALSE;
	bTellMPQChanges = FALSE;
	pendingNotices.clear();
	LeaveCriticalSection(&g_csDataLock);

	// Close the patch context
	if (hPatchContext && lpPatchContext)
	{
		CloseContext(hPatchContext, lpPatchContext);

		hPatchContext = NULL;
		lpPatchContext = NULL;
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
