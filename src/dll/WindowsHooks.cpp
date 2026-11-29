/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// WindowsHooks.cpp : Windows' hooks: the processes the game starts, its windows, the DLLs it
// loads, the functions it looks up, and its exit

#include "dll/GameState.h"

HMODULE hKernel32 = NULL;	// Constant

// The User32 functions that show windows, which are hooked to tell new-style plugins of the game's first window
typedef HWND (WINAPI *CreateWindowExAPtr)(DWORD dwExStyle, LPCSTR lpClassName, LPCSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam);
typedef HWND (WINAPI *CreateWindowExWPtr)(DWORD dwExStyle, LPCWSTR lpClassName, LPCWSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam);
typedef BOOL (WINAPI *ShowWindowPtr)(HWND hWnd, int nCmdShow);

// Whether they're hooked: only if a plugin asks to be told of the window, so nothing changes for games run without such a plugin. Set once every plugin has loaded, so before any of the game's code runs, then constant.
BOOL bWatchWindows = FALSE;
HMODULE hUser32 = NULL;	// Constant
// The functions' true addresses, as they are in import tables
FARPROC fnCreateWindowExA = NULL, fnCreateWindowExW = NULL, fnShowWindow = NULL;	// Constant
// Set once the plugins have been told of the game's first window, or it's too late to: the game is exiting
static LONG nGameWindowTold = 0;

// Patch function which hooks the CreateProcessA call. This is necessary because we will usually want to inject the MPQDraft DLL into the child process as well.
BOOL WINAPI PatchCreateProcessA(
  LPCSTR lpApplicationName,				 // name of executable module
  LPSTR lpszCommandLine,					  // command line string
  LPSECURITY_ATTRIBUTES lpProcessAttributes, // SD
  LPSECURITY_ATTRIBUTES lpThreadAttributes,  // SD
  BOOL bInheritHandles,					  // handle inheritance option
  DWORD dwCreationFlags,					 // creation flags
  LPVOID lpEnvironment,					  // new environment block
  LPCSTR lpCurrentDirectory,				// current directory name
  LPSTARTUPINFOA lpStartupInfo,			   // startup information
  LPPROCESS_INFORMATION lpProcessInformation // process information
)
{
	QDebugWriteEntry("PatchCreateProcessA(\"%s\", \"%s\", x, x, %d, x, 0x%lX, \"%s\", x, x)",
		(lpApplicationName ? lpApplicationName : "NULL"),
		(lpszCommandLine ? lpszCommandLine : "NULL"),
		bInheritHandles, dwCreationFlags,
		(lpCurrentDirectory ? lpCurrentDirectory : "NULL"));

	// The child is told which program started it
	char szOwnPath[MPQDRAFT_MAX_PATH] = "";
	GetModuleFileNameA(NULL, szOwnPath, sizeof(szOwnPath));
	szOwnPath[sizeof(szOwnPath) - 1] = '\0';

	// The shunt count is how often the game's own program starts again before it's patched, so other programs, such as a launcher, pass it on as it is
	const DWORD nChildShunts = g_patch.bIsTargetProgram && g_patch.nShuntRemaining > 0 ? g_patch.nShuntRemaining - 1 : g_patch.nShuntRemaining;
	BOOL bRetVal = CreateAndPatchProcess(lpApplicationName, lpszCommandLine, lpProcessAttributes, lpThreadAttributes, bInheritHandles, dwCreationFlags | CREATE_SUSPENDED, lpEnvironment, lpCurrentDirectory, lpStartupInfo, lpProcessInformation, g_patch.hPatchContext, g_patch.hRunning, nChildShunts, g_patch.nProcessDepth + 1, g_patch.nEarlierTargets + (g_patch.bIsThisPatchTarget ? 1 : 0), szOwnPath, (LPPATCHERENTRYPOINT)MPQDraftInitialize);

	QDebugWriteEntry("PatchCreateProcessA : CreateAndPatchProcess returned %d, process ID %lu, thread ID %lu", bRetVal, lpProcessInformation->dwProcessId, lpProcessInformation->dwThreadId);

	if (bRetVal)
	{
		if (!(dwCreationFlags & CREATE_SUSPENDED))
			ResumeThread(lpProcessInformation->hThread);
	}

	return bRetVal;
}

// Tells new-style plugins of the game's first window: the first top-level window of this process that's visible after one of the functions we hook has created or shown it. Once, even if several threads show windows. Call without g_csDataLock held, so plugins can use the server.
static void NoteWindowShown(IN HWND hWnd)
{
	// Our hooks can be in place without any plugin wanting to be told, if a plugin hooks the same functions, and then already while the plugins load
	if (!bWatchWindows || nGameWindowTold || !hWnd)
		return;

	// Child windows are inside another window, and message-only windows aren't shown at all
	if (!IsWindowVisible(hWnd) || GetAncestor(hWnd, GA_PARENT) != GetDesktopWindow())
		return;

	// A game can show another program's window
	DWORD dwProcessID = 0;
	GetWindowThreadProcessId(hWnd, &dwProcessID);
	if (dwProcessID != GetCurrentProcessId())
		return;

	if (InterlockedExchange(&nGameWindowTold, 1))
		return;

	QDebugWriteEntry("NoteWindowShown : The game's first window is %p", hWnd);
	for (DWORD iCurPlugin = 0; iCurPlugin < g_plugins.nNumPlugins; iCurPlugin++)
	{
		CPluginCall call(iCurPlugin, "OnGameWindow");
		g_plugins.pPlugins[iCurPlugin]->OnGameWindow(hWnd);
	}
}

// The hooks of the functions that show windows. They change nothing for the game: the window has been created or shown by the time we look at it, and the error code is left as the real function set it, as what we call afterwards may change it.
HWND WINAPI PatchCreateWindowExA(DWORD dwExStyle, LPCSTR lpClassName, LPCSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam)
{
	HWND hWnd = CreateWindowExA(dwExStyle, lpClassName, lpWindowName, dwStyle, X, Y, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam);
	const DWORD dwError = GetLastError();

	NoteWindowShown(hWnd);

	SetLastError(dwError);
	return hWnd;
}

HWND WINAPI PatchCreateWindowExW(DWORD dwExStyle, LPCWSTR lpClassName, LPCWSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam)
{
	HWND hWnd = CreateWindowExW(dwExStyle, lpClassName, lpWindowName, dwStyle, X, Y, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam);
	const DWORD dwError = GetLastError();

	NoteWindowShown(hWnd);

	SetLastError(dwError);
	return hWnd;
}

BOOL WINAPI PatchShowWindow(HWND hWnd, int nCmdShow)
{
	BOOL bRetVal = ShowWindow(hWnd, nCmdShow);
	const DWORD dwError = GetLastError();

	NoteWindowShown(hWnd);

	SetLastError(dwError);
	return bRetVal;
}

void AddImportHook(IN OUT IMPORTHOOKLIST &list, IN HMODULE hExportModule, IN LPCSTR lpszName, IN FARPROC pfnOldFunction, IN FARPROC pfnNewFunction)
{
	assert(list.nHooks < MAX_IMPORT_HOOKS);
	if (!hExportModule || !pfnOldFunction || list.nHooks >= MAX_IMPORT_HOOKS)
		return;

	IMPORTHOOK hook = { hExportModule, pfnOldFunction, pfnNewFunction, 0 };
	list.hooks[list.nHooks] = hook;
	list.lpszNames[list.nHooks] = lpszName;
	list.nHooks++;
}

// Puts the hooks in a module and the modules it imports, walking them once for all the hooks
void PatchImportHooks(IN HMODULE hModule, IN OUT IMPORTHOOKLIST &list, IN LPCSTR lpszCaller)
{
	try
	{
		ModuleSet modules;
		DWORD dwPatchCount = PatchImportEntries(hModule, list.hooks, list.nHooks, &modules, TRUE);
		QDebugWriteEntry("%s : PatchImportEntries returned 0x%lX for %lu functions in %d modules", lpszCaller, dwPatchCount, list.nHooks, (int)modules.size());
	}
	catch (...)
	{
		QDebugWriteEntry("%s : PatchImportEntries ran out of memory", lpszCaller);
	}

	for (DWORD i = 0; i < list.nHooks; i++)
		QDebugWriteEntry("%s : %s patched %lu times", lpszCaller, list.lpszNames[i], list.hooks[i].nPatched);
}

// Adds the functions that show windows to the hooks
void AddWindowHooks(IN OUT IMPORTHOOKLIST &list)
{
	HMODULE hUser32 = GetModuleHandleA("User32.dll");
	AddImportHook(list, hUser32, "CreateWindowExA", fnCreateWindowExA, FunctionCast<FARPROC>(PatchCreateWindowExA));
	AddImportHook(list, hUser32, "CreateWindowExW", fnCreateWindowExW, FunctionCast<FARPROC>(PatchCreateWindowExW));
	AddImportHook(list, hUser32, "ShowWindow", fnShowWindow, FunctionCast<FARPROC>(PatchShowWindow));
}

// Hooks the functions that show windows, in a module and the modules it imports
static void PatchWindowFunctions(IN HMODULE hModule)
{
	IMPORTHOOKLIST list = {};
	AddWindowHooks(list);
	PatchImportHooks(hModule, list, "PatchWindowFunctions");
}

// Starts watching for the game's first window, if a plugin asks to be told of it. Called once every plugin has loaded, so that a window a plugin shows while it starts isn't taken for the game's. The plugins' own DLLs aren't hooked, only the game's and those loaded from now on, as it's the game's window we're after.
// Finds the functions that show windows. Returns FALSE if the game doesn't have User32 loaded.
BOOL FindWindowFunctions()
{
	if (fnCreateWindowExA && fnCreateWindowExW && fnShowWindow)
		return TRUE;

	HMODULE hFound = GetModuleHandleA("User32.dll");
	if (!hFound)
		return FALSE;

	FARPROC fnA = GetProcAddress(hFound, "CreateWindowExA"), fnW = GetProcAddress(hFound, "CreateWindowExW"), fnShow = GetProcAddress(hFound, "ShowWindow");
	QDebugWriteEntry("FindWindowFunctions : User32 at %p, functions at %p, %p, %p", hFound, fnA, fnW, fnShow);
	if (!fnA || !fnW || !fnShow)
		return FALSE;

	fnCreateWindowExA = fnA;
	fnCreateWindowExW = fnW;
	fnShowWindow = fnShow;
	hUser32 = hFound;
	return TRUE;
}

void WatchForGameWindow()
{
	BOOL bWanted = FALSE;
	for (DWORD iCurPlugin = 0; iCurPlugin < g_plugins.nNumPlugins; iCurPlugin++)
		bWanted = bWanted || g_plugins.pPlugins[iCurPlugin]->WantsGameWindow();
	if (!bWanted)
		return;

	if (!FindWindowFunctions())
		return;

	bWatchWindows = TRUE;
	PatchWindowFunctions(GetModuleHandleA(NULL));
	// Where a plugin has hooked them, our hooks are below the plugin's already
}

// Tells new-style plugins that the game is exiting, once, even if several threads call ExitProcess. Old-style plugins are never told, as TerminatePlugin was meant to unload a plugin, which isn't safe (see below), and some plugins, such as ThunderGraft, don't survive it.
static void NotifyPluginsOfGameExit()
{
	static LONG nNotified = 0;
	if (InterlockedExchange(&nNotified, 1))
		return;

	// A window shown from now on isn't told of
	InterlockedExchange(&nGameWindowTold, 1);

	// In the opposite order they were loaded, as plugins loaded later may depend on earlier ones
	for (long iCurPlugin = (long)g_plugins.nNumPlugins - 1; iCurPlugin >= 0; iCurPlugin--)
	{
		QDebugWriteEntry("NotifyPluginsOfGameExit : Plugin slot %ld", iCurPlugin);
		CPluginCall call((DWORD)iCurPlugin, "OnGameExit");
		g_plugins.pPlugins[iCurPlugin]->OnGameExit();
	}
}

/*
	We hook ExitProcess so that MPQDraft can clean up, and tell plugins, while the process is still intact. Once the real ExitProcess starts, Windows ends every other thread wherever it is, possibly holding locks, and then sends DLL_PROCESS_DETACH to each DLL, in no particular order and under the loader lock.

	Plugins are never unloaded, and the old-style TerminatePlugin, which was meant to undo a plugin's patches, is never called. The original plan was to call TerminatePlugin and unload plugins on DLL_PROCESS_DETACH, which fails for several reasons:
	- There's no telling whether MPQDraft's DLL_PROCESS_DETACH comes before or after a plugin's, so a plugin might already be torn down.
	- Little is safe in DllMain, due to the loader lock.
	- Plugins hook functions in other modules. Another thread can read a hook's address, be preempted, and call it after the hook has been removed, so a plugin can never be sure no more calls arrive. Unloading the plugin's DLL would make such a call crash.

	OnGameExit avoids these by only being a notification: it's called here, before the real ExitProcess, the plugin keeps its hooks working, and its DLL stays loaded. It's not called on a crash or TerminateProcess, as nothing here runs then.
*/
void WINAPI PatchExitProcess(IN DWORD nExitCode)
{
	QDebugWriteEntry("PatchExitProcess(%lu)", nExitCode);

	// The plugins are about to be told the game is exiting, so they aren't told of MPQs that open or close from now on,
	// such as one a plugin closes in OnGameExit, or another thread opens meanwhile. The patch MPQs stay open: other threads
	// may still be reading from them, until Windows ends those, and so may the game's own DLLs as they're unloaded.
	// Windows frees them with the process.
	EnterCriticalSection(&g_csDataLock);
	g_mpqs.bTellMPQChanges = FALSE;
	g_mpqs.pendingNotices.clear();
	LeaveCriticalSection(&g_csDataLock);

	// Before the patch MPQs close, so plugins can still read them, and outside the lock, so a plugin can't deadlock against a game thread holding it
	NotifyPluginsOfGameExit();

	ReportStormNeverLoaded();

	// Goodnight, world
	ExitProcess(nExitCode);
}

// A game that didn't have Storm when it started may load it with LoadLibrary, itself or as a DLL another one imports. Once it's there, it's watched as if it had been there from the start, and our MPQs are loaded, once the LoadLibrary that loaded it has returned. By then the DllMain of Storm, and of the DLL that brought it in, have run, so the archives they opened aren't tracked and didn't see the patch MPQs.
//
// Every LoadLibrary hook comes here, and its caller may hold the loader lock, in a DllMain. So Storm is looked for without g_csDataLock: a thread holding that may be waiting for the loader lock itself. bStormPending only goes from TRUE to FALSE, so once Storm is found, no lock is taken at all.
static volatile LONG lLookingForStorm = 0;

void LocateLateStorm()
{
	if (!InterlockedCompareExchange((volatile LONG*)&g_storm.bStormPending, 0, 0))
		return;

	// One thread looks at a time. Another that loads a DLL meanwhile doesn't wait for it, as it may hold the loader lock the first is waiting for; Storm is then found by the next LoadLibrary.
	if (InterlockedCompareExchange(&lLookingForStorm, 1, 0) != 0)
		return;

	// Only this thread writes g_storm's module and functions until bStormPending is FALSE, and nothing reads them before bWatchStorm is TRUE
	if (!g_storm.bStormPending || !LocateStorm())
	{
		InterlockedExchange(&lLookingForStorm, 0);
		return;
	}
	const BOOL bFoundFunctions = GetFunctionPointers();
	QDebugWriteEntry("LocateLateStorm : GetFunctionPointers returned %d", bFoundFunctions);

	EnterCriticalSection(&g_csDataLock);
	InterlockedExchange((volatile LONG*)&g_storm.bStormPending, FALSE);
	InterlockedExchange(&lLookingForStorm, 0);
	if (!bFoundFunctions)
	{
		LeaveCriticalSection(&g_csDataLock);
		if (g_patch.bLoadMPQs)
		{
			FatalGameError("The game does not appear to use MPQs, so the MPQs of the mod can't be loaded in it.");
			MPQDraftAbort();
		}
		return;
	}

	// The function pointers first, as the hooks only go by bWatchStorm
	g_storm.bWatchStorm = TRUE;

	if (g_patch.bLoadMPQs)
	{
		const BOOL bRetVal = LoadPatchMPQs();
		QDebugWriteEntry("LocateLateStorm : LoadPatchMPQs returned %d", bRetVal);
		if (!bRetVal)
		{
			ShowPatchMPQError();
			MPQDraftAbort();
		}
	}
	LeaveCriticalSection(&g_csDataLock);
	TellMPQChanges();

	if (g_patch.bLoadMPQs && g_patch.bIsThisPatchTarget)
		WriteGameNote(GAME_NOTE_PATCHED);
}

// Whether the game ended without ever loading Storm, so our MPQs never were. Reported as the game exits.
void ReportStormNeverLoaded()
{
	EnterCriticalSection(&g_csDataLock);
	const BOOL bNeverLoaded = g_storm.bStormPending && g_patch.bLoadMPQs;
	LeaveCriticalSection(&g_csDataLock);

	if (bNeverLoaded)
		FatalGameError("The game does not appear to use MPQs, so the MPQs of the mod couldn't be loaded in it.");
}

// Patches a DLL the game or a plugin has just loaded, or a plugin itself, so that it goes through our hooked MPQ functions too, as do the DLLs it imports
void PatchLoadedModule(IN HMODULE hModule)
{
	if (!hModule)
		return;

	// It may be Storm, or import it, so Storm is watched before the DLL is patched
	LocateLateStorm();

	BOOL bRetVal = PatchModuleFunctions(hModule);
	QDebugWriteEntry("PatchLoadedModule : PatchModuleFunctions returned %d", bRetVal);
}

// The flags of LoadLibraryEx that load a DLL only to read it, so it has no import table of its own to patch, and its handle isn't the module's address
static const DWORD dwLoadAsDataFlags = LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE;

// Functions that replace LoadLibraryA, LoadLibraryW, LoadLibraryExA and LoadLibraryExW. Every DLL loaded by the game or one of the plugins has to be patched. The last error is kept as the real function left it.
HMODULE WINAPI PatchLoadLibraryA(IN LPCSTR lpFileName)
{
	QDebugWriteEntry("PatchLoadLibraryA(\"%s\")", lpFileName);

	HMODULE hModule = LoadLibraryA(lpFileName);
	const DWORD dwError = GetLastError();
	QDebugWriteEntry("PatchLoadLibraryA : LoadLibraryA returned %p", hModule);

	PatchLoadedModule(hModule);
	SetLastError(dwError);
	return hModule;
}

HMODULE WINAPI PatchLoadLibraryW(IN LPCWSTR lpFileName)
{
	QDebugWriteEntry("PatchLoadLibraryW()");

	HMODULE hModule = LoadLibraryW(lpFileName);
	const DWORD dwError = GetLastError();
	QDebugWriteEntry("PatchLoadLibraryW : LoadLibraryW returned %p", hModule);

	PatchLoadedModule(hModule);
	SetLastError(dwError);
	return hModule;
}

HMODULE WINAPI PatchLoadLibraryExA(IN LPCSTR lpFileName, HANDLE hFile, IN DWORD dwFlags)
{
	QDebugWriteEntry("PatchLoadLibraryExA(\"%s\", 0x%lX)", lpFileName, dwFlags);

	HMODULE hModule = LoadLibraryExA(lpFileName, hFile, dwFlags);
	const DWORD dwError = GetLastError();
	QDebugWriteEntry("PatchLoadLibraryExA : LoadLibraryExA returned %p", hModule);

	if (!(dwFlags & dwLoadAsDataFlags))
		PatchLoadedModule(hModule);
	SetLastError(dwError);
	return hModule;
}

HMODULE WINAPI PatchLoadLibraryExW(IN LPCWSTR lpFileName, HANDLE hFile, IN DWORD dwFlags)
{
	QDebugWriteEntry("PatchLoadLibraryExW(0x%lX)", dwFlags);

	HMODULE hModule = LoadLibraryExW(lpFileName, hFile, dwFlags);
	const DWORD dwError = GetLastError();
	QDebugWriteEntry("PatchLoadLibraryExW : LoadLibraryExW returned %p", hModule);

	if (!(dwFlags & dwLoadAsDataFlags))
		PatchLoadedModule(hModule);
	SetLastError(dwError);
	return hModule;
}

// Hook for GetProcAddress. This is yet another vertex of our polygon of "sandboxing" of the host process. We've already patched the import tables of all the modules we've found in the process. Now we need to make sure that calls to GetProcAddress (the other way of getting the address of a function) suffer the same fate for the functions we need to hook.
FARPROC WINAPI PatchGetProcAddress(IN HMODULE hModule, IN LPCSTR lpProcName)
{
	// Recall that lpProcName can be either a function name or a function ordinal. These are easy to differentiate because ordinals go from 0-65535, meaning they would be invalid pointers (specifically, falling in the NULL pointer sentinel region of the address space).
	/*QDebugWriteEntry("PatchGetProcAddress(0x%X, \"%s\"/0x%X)", hModule,
		((DWORD)lpProcName > 64 << 10) ? lpProcName : "NaN", lpProcName);*/

	UINT_PTR dwOrdinal = (UINT_PTR)lpProcName;
	const BOOL bIsOrdinal = dwOrdinal < 0x10000;

	// A function a plugin has hooked: its hook is above ours, if we have one
	if (g_hooks.nHookedFunctions)
	{
		FARPROC pfnReal = GetProcAddress(hModule, lpProcName);
#ifdef __GNUC__
		void *lpCaller = __builtin_return_address(0);
#else
		void *lpCaller = NULL;
#endif
		FARPROC pfnHook = pfnReal ? FindPluginHook(hModule, pfnReal, lpCaller) : NULL;
		if (pfnHook)
			return pfnHook;
	}

	// If we're not watching Storm, we don't really care if they use our MPQ functions or not
	if (g_storm.bWatchStorm)
	{
		// Ensure it's a Storm ordinal
		if ((hModule == g_storm.hStormDLL) && bIsOrdinal)
		{
			if (dwOrdinal == nOpenArchiveOrd)
				return FunctionCast<FARPROC>(PatchOpenArchive);
			if (dwOrdinal == nCloseArchiveOrd)
				return FunctionCast<FARPROC>(PatchCloseArchive);

			// Not every Storm has the functions below. If this one doesn't, the game must be told, as our hooks would have nothing to call.
			if (dwOrdinal == nOpenFileAsArchiveOrd && g_storm.SFileOpenFileAsArchive)
				return FunctionCast<FARPROC>(PatchOpenFileAsArchive);
			if (dwOrdinal == nOpenPathAsArchiveOrd && g_storm.SFileOpenPathAsArchive)
				return FunctionCast<FARPROC>(PatchOpenPathAsArchive);

			// Catch the extended ones if necessary
			if (g_patch.bRedirectReads)
			{
				if (dwOrdinal == nOpenFileExOrd)
					return FunctionCast<FARPROC>(PatchOpenFileEx);

				if (dwOrdinal == nLoadFileExOrd && g_storm.SFileLoadFileEx)
					return FunctionCast<FARPROC>(PatchLoadFileEx);
				if (dwOrdinal == g_storm.nLoadFileEx2Ord && g_storm.SFileLoadFileEx2)
					return FunctionCast<FARPROC>(PatchLoadFileEx2);
			}
		}
	}

	// Finally, check if it's one of our Kernel32 hooks. These are looked up by name, and an ordinal isn't a string that can be compared.
	if ((hModule == hKernel32) && !bIsOrdinal)
	{
		// Only where the game is patched in the processes it starts, as with the import table
		if (!_stricmp(lpProcName, "CreateProcessA") && !g_patch.bNoSpawning)
			return FunctionCast<FARPROC>(PatchCreateProcessA);
		if (!_stricmp(lpProcName, "ExitProcess"))
			return FunctionCast<FARPROC>(PatchExitProcess);
		if (!_stricmp(lpProcName, "LoadLibraryA"))
			return FunctionCast<FARPROC>(PatchLoadLibraryA);
		if (!_stricmp(lpProcName, "LoadLibraryW"))
			return FunctionCast<FARPROC>(PatchLoadLibraryW);
		if (!_stricmp(lpProcName, "LoadLibraryExA"))
			return FunctionCast<FARPROC>(PatchLoadLibraryExA);
		if (!_stricmp(lpProcName, "LoadLibraryExW"))
			return FunctionCast<FARPROC>(PatchLoadLibraryExW);
		if (!_stricmp(lpProcName, "GetProcAddress"))
			return FunctionCast<FARPROC>(PatchGetProcAddress);
	}

	// And the functions that show windows, if we're watching for the game's first
	if (bWatchWindows && (hModule == hUser32) && !bIsOrdinal)
	{
		if (!strcmp(lpProcName, "CreateWindowExA"))
			return FunctionCast<FARPROC>(PatchCreateWindowExA);
		if (!strcmp(lpProcName, "CreateWindowExW"))
			return FunctionCast<FARPROC>(PatchCreateWindowExW);
		if (!strcmp(lpProcName, "ShowWindow"))
			return FunctionCast<FARPROC>(PatchShowWindow);
	}

	// Answer E: none of the above
	FARPROC pfnProc = GetProcAddress(hModule, lpProcName);

	return pfnProc;
}
