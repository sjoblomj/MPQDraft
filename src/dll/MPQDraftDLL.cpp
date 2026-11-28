/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include <windows.h>
#include <tlhelp32.h>
#include <assert.h>
#include <crtdbg.h>
#include <algorithm>
#include <map>
#include <memory>
#include <vector>
#include "common/QDebug.h"
#include "common/FunctionCast.h"
#include "dll/MPQDraftDLL.h"
#include "dll/CrashLog.h"
#include "core/PatchLimits.h"
#include "core/PluginLoader.h"
#include "core/TextEncoding.h"
#include "core/GameData.h"
#include "core/PluginDescription.h"
#include "core/PluginSettings.h"
#include "core/ProgramVersion.h"
#include "core/GameReports.h"
#include "core/LaunchPaths.h"

// Typedefs for the Storm function pointers we're going to use in this DLL
typedef BOOL (WINAPI *SFileOpenArchivePtr)(IN LPCSTR lpFileName, IN DWORD dwPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ);
typedef BOOL (WINAPI *SFileCloseArchivePtr)(IN HANDLE hMPQ);

typedef BOOL (WINAPI *SFileOpenFileExPtr)(IN HANDLE hMPQ, IN LPCSTR lpFileName, IN DWORD dwSearchScope, OUT HANDLE *lphFile);
typedef DWORD (WINAPI *SFileGetFileSizePtr)(IN HANDLE hFile, OUT OPTIONAL LPDWORD lpFileSizeHigh);
typedef BOOL (WINAPI *SFileReadFilePtr)(IN HANDLE hFile, OUT LPVOID lpBuffer, IN DWORD nBytes, OUT LPDWORD lpnBytesRead, IN OPTIONAL LPVOID lpOverlapped);
typedef BOOL (WINAPI *SFileCloseFilePtr)(IN HANDLE hFile);

typedef BOOL (WINAPI *SFileLoadFileExPtr)(IN HANDLE hMPQ, IN LPCSTR lpFileName, OUT LPVOID *lplpFileData, OUT LPDWORD lpFileSize, IN DWORD dwParam5, IN DWORD dwSearchScope, DWORD dwParam7);
typedef BOOL (WINAPI *SFileLoadFileEx2Ptr)(IN HANDLE hMPQ, IN LPCSTR lpFileName, OUT LPVOID *lplpFileData, OUT LPDWORD lpFileSize, IN DWORD dwParam5, IN DWORD dwSearchScope, DWORD dwParam7, DWORD dwParam8);

typedef BOOL (WINAPI *SFileOpenFileAsArchivePtr)(IN HANDLE hMPQ, IN LPCSTR lpszFileName, IN DWORD dwPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ);
typedef BOOL (WINAPI *SFileOpenPathAsArchivePtr)(IN HANDLE hParentMPQ, IN LPCSTR lpszPath, IN DWORD nArchivePriority, IN DWORD dwUnused, OUT HANDLE *lphChildArchive);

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
static BOOL bNoSpawning = FALSE;

DWORD nShuntRemaining;	// *Constant
// Where this process is among those of the patch, as MPQDRAFTPATCHERDATA has it, and whether it's the patch target itself. Set up as the process starts, then constant.
static DWORD nProcessDepth = 0;
static DWORD nEarlierTargets = 0;
static char szParentPath[MPQDRAFT_MAX_PATH] = "";
static BOOL bIsThisPatchTarget = FALSE;
// Whether this process runs the game's program, patched or not yet, as with a shunt count. Set up as the process starts, then constant.
static BOOL bIsTargetProgram = FALSE;
// The event that keeps MPQDraft waiting while the game runs, or NULL if this process doesn't keep it waiting. See WaitForContextClose. Set up as the process starts, then constant.
static HANDLE hRunning = NULL;
static BOOL IsTargetProgram();

// What operations should be done in this process
BOOL bLoadMPQs = FALSE; // *Constant
BOOL bLoadPlugins = FALSE; // *Constant
// Whether Storm's archive functions are hooked: always when loading MPQs, and when loading plugins if the host has Storm, so that new-style plugins can be told which MPQs are open
BOOL bWatchStorm = FALSE; // *Set once, when Storm is found
// Whether Storm still has to be found, as it wasn't loaded when the game started, and the game may still load it with LoadLibrary
static BOOL bStormPending = FALSE; // Protected by g_csDataLock
// Whether reads that name an archive are sent through the priority chain instead. Only when loading MPQs, as it's there so that ours win.
BOOL bRedirectReads = FALSE; // *Constant

BOOL bHideFailureMessage = FALSE; // *Constant

// The file that collects what the plugins and we ourselves report, copied from the patch context as the process starts, then constant. Empty if nothing collects the reports.
static char szReportFile[MPQDRAFT_MAX_PATH] = "";

// The file name without its folder
static LPCSTR BaseName(IN LPCSTR lpszPath)
{
	LPCSTR lpszSlash = strrchr(lpszPath, '\\');
	return lpszSlash ? lpszSlash + 1 : lpszPath;
}

// Errors of our own: see "Telling why the patch failed" below
static void ReportOwnError(IN LPCSTR lpszFile, IN const std::string &message);
static void FatalGameError(IN const std::string &message);
static void WriteGameNote(IN const char *lpszNote);
static void ReportStormNeverLoaded();
static std::string SystemMessage(IN DWORD dwError);
// Why LoadPlugins failed, if it wasn't a plugin that stopped the game
static std::string pluginLoadError;

// MPQ-loading variables

// Whether we've loaded our patch MPQs yet
BOOL bMPQsLoaded = FALSE; // *Protected by g_csDataLock

// An MPQ open in the game, as new-style plugins are told of it
struct OPENMPQ
{
	HANDLE hMPQ;
	DWORD dwMPQID;		// Given when it's opened, and never given again, so later ones have higher IDs
	DWORD dwKind;		// MPQDRAFT_MPQ_*
	DWORD dwPriority;
	std::string fileName;	// UTF-8
};

// The ID the next MPQ opened gets. IDs start from 1, as 0 is never an MPQ's.
static DWORD dwNextMPQID = 1; // Protected by g_csDataLock

// An MPQ opening or closing, for new-style plugins' OnMPQChange. Noted while g_csDataLock is held, and told once it's released, on the thread that opened or closed the MPQ, so plugins can use the server then.
struct MPQNOTICE
{
	DWORD dwThreadID;
	DWORD dwChange;		// MPQDRAFT_MPQ_OPENED or MPQDRAFT_MPQ_CLOSED
	OPENMPQ mpq;
	DWORD dwPatchIndex;
};
// Never freed, like hostMPQs, as the hooks can still be called after this DLL is unloaded
static std::vector<MPQNOTICE> &pendingNotices = *new std::vector<MPQNOTICE>; // Protected by g_csDataLock
// Set once the plugins have loaded, and cleared as the game exits, so plugins are only told of changes in between
static BOOL bTellMPQChanges = FALSE; // Protected by g_csDataLock

// Notes that an MPQ opened or closed, to tell the plugins. Call with g_csDataLock held.
static void NoteMPQChange(IN DWORD dwChange, IN const OPENMPQ &mpq, IN DWORD dwPatchIndex)
{
	if (!bTellMPQChanges)
		return;

	MPQNOTICE notice;
	notice.dwThreadID = GetCurrentThreadId();
	notice.dwChange = dwChange;
	notice.mpq = mpq;
	notice.dwPatchIndex = dwPatchIndex;
	pendingNotices.push_back(notice);
}

// The MPQs the host process has opened through our hooks. Our MPQs are loaded in MPQDraftInitialize, before any of the host's code runs, and unloaded when the host closes its last MPQ. If the host then opens an MPQ again, ours are loaded again. Handles are kept rather than counted, so that closing an MPQ we didn't see opened, such as through a function we don't hook, or a close that fails, can't unload ours early.
// Never freed: when the game exits, its own DLLs are unloaded after this one, and the hooks in their imports can still be called from them
static std::vector<OPENMPQ> &hostMPQs = *new std::vector<OPENMPQ>; // Protected by g_csDataLock
// Set while the plugins are loading. MPQs opened then are the plugins' own, as none of the host's code has run yet, so they aren't counted: a plugin that opens and closes one of its own would otherwise unload ours before the game starts.
static BOOL bLoadingPlugins = FALSE; // Protected by g_csDataLock

// Notes an MPQ the host opened, by the name it was opened by, in the system code page. Call with g_csDataLock held.
static void AddHostMPQ(IN HANDLE hMPQ, IN DWORD dwKind, IN DWORD dwPriority, IN LPCSTR lpszFileName)
{
	if (bLoadingPlugins)
		return;

	OPENMPQ mpq;
	mpq.hMPQ = hMPQ;
	mpq.dwMPQID = dwNextMPQID++;
	mpq.dwKind = dwKind;
	mpq.dwPriority = dwPriority;
	mpq.fileName = lpszFileName ? ansiToUtf8(lpszFileName) : std::string();
	hostMPQs.push_back(mpq);
	NoteMPQChange(MPQDRAFT_MPQ_OPENED, mpq, MPQDRAFT_NOT_A_PATCH_MPQ);
}

// Notes that the host closed an MPQ, and unloads ours if it was the host's last. Call with g_csDataLock held.
static void RemoveHostMPQ(IN HANDLE hMPQ)
{
	std::vector<OPENMPQ>::iterator it = hostMPQs.begin();
	while (it != hostMPQs.end() && it->hMPQ != hMPQ)
		++it;
	if (it == hostMPQs.end())
		return;

	NoteMPQChange(MPQDRAFT_MPQ_CLOSED, *it, MPQDRAFT_NOT_A_PATCH_MPQ);
	hostMPQs.erase(it);
	if (hostMPQs.empty() && bMPQsLoaded)
		UnloadPatchMPQs();
}
DWORD nOpenPatchMPQs = 0; // Protected by g_csDataLock
HANDLE hOpenPatchMPQs[MAX_PATCH_MPQS]; // Protected by g_csDataLock
static DWORD dwPatchMPQIDs[MAX_PATCH_MPQS]; // Protected by g_csDataLock

// The priority the patch MPQ dwIndex is opened with
static DWORD PatchMPQPriority(IN DWORD dwIndex)
{
	return 10000 + dwIndex;
}

// The open patch MPQ dwIndex, as plugins are told of it. Call with g_csDataLock held.
static OPENMPQ DescribePatchMPQ(IN DWORD dwIndex)
{
	OPENMPQ mpq;
	mpq.hMPQ = hOpenPatchMPQs[dwIndex];
	mpq.dwMPQID = dwPatchMPQIDs[dwIndex];
	mpq.dwKind = MPQDRAFT_MPQ_PATCH;
	mpq.dwPriority = PatchMPQPriority(dwIndex);
	// The patch MPQs are opened in the order of their names in the context, which never changes
	mpq.fileName = ansiToUtf8((LPCSTR)lpPatchContext + lpPatchContext->dwMPQNamesOffset + dwIndex * MPQDRAFT_MAX_PATH);
	return mpq;
}

// Plugin-related variables
CPluginServer PluginServer; // Constant

// What each new-style plugin gets in place of PluginServer: its own server, which
// knows the plugin's component number. The server is the first member, so the
// rest can be found from the pointer the plugin passes back.
struct PLUGINSERVER2ENTRY
{
	MPQDRAFTSERVER2 server;
	DWORD dwComponentID;
};
static PLUGINSERVER2ENTRY PluginServers2[MAX_MPQDRAFT_PLUGINS]; // Set up by LoadPlugins, then constant

// Only servers MPQDraft gave out are accepted. Returns NULL for any other.
static const PLUGINSERVER2ENTRY *FindServer2(IN const MPQDRAFTSERVER2 *lpServer)
{
	for (DWORD i = 0; i < MAX_MPQDRAFT_PLUGINS; i++)
	{
		if (lpServer == &PluginServers2[i].server)
			return &PluginServers2[i];
	}
	return NULL;
}

static BOOL WINAPI Server2GetPluginModule(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwModuleID, OUT LPSTR lpszFileName, IN DWORD nBufferSize)
{
	const PLUGINSERVER2ENTRY *lpEntry = FindServer2(lpServer);

	char szFileName[MPQDRAFT_MAX_PATH] = "";
	if (!lpEntry || !lpszFileName || !PluginServer.GetPluginModule(lpEntry->dwComponentID, dwModuleID, szFileName))
		return FALSE;

	// New-style plugins use UTF-8
	const std::string fileName = ansiToUtf8(szFileName);
	if (fileName.length() >= nBufferSize)
		return FALSE;

	memcpy(lpszFileName, fileName.c_str(), fileName.length() + 1);
	return TRUE;
}

// The number of plugins, the plugins, and their DLL handles
DWORD nNumPlugins = 0; // Constant
CPlugin *pPlugins[MAX_MPQDRAFT_PLUGINS]; // Constant

static void WriteMPQInfo(OUT BYTE *lpInfo, IN DWORD cbMPQInfo, IN DWORD dwMPQID, IN DWORD dwKind, IN DWORD dwPriority, IN DWORD dwPatchIndex, IN const std::string &fileName);

// The hooks plugins make through their servers, which are further down. How many functions are hooked, the hook that the module that called GetProcAddress from lpCaller should get for a function, or NULL if it isn't hooked, and putting the hooks into the import tables of every module.
static volatile LONG nHookedFunctions = 0;
static FARPROC FindPluginHook(IN HMODULE hExporter, IN FARPROC pfnReal, IN void *lpCaller);
static void ApplyPluginHooks();

/*
	Crashes in plugins. A crash inside a plugin used to end the game with nothing to say whose fault it was. So each call into a plugin is made with a CPluginCall on the stack, which puts an exception handler of ours around the call. If an exception leaves the call, that is, nothing inside the plugin handled it, the handler reports which plugin and which call it was, as an error in the report file, and ends the game. It doesn't let the exception go on to the game's own handlers, as the plugin was stopped half-way and the game can't be expected to work afterwards.

	Only calls we make are covered. A crash in one of a plugin's own hooks or threads has no call of ours around it.

	The compiler has no __try, so the handler is put in the thread's list of handlers by hand, which is how __try works on 32-bit x86. The frame has to be on the stack, so a CPluginCall must be a local variable. Exceptions handled inside the call never reach the handler: Windows asks the innermost handlers first.
*/
struct PLUGINCALLFRAME
{
	EXCEPTION_REGISTRATION_RECORD record;	// Must come first: Windows gives the handler this record's address
	DWORD iPlugin;
	LPCSTR lpszCall;
};

static void ReportPluginCrash(IN DWORD iPlugin, IN LPCSTR lpszCall, IN EXCEPTION_RECORD *lpRecord, IN CONTEXT *lpContext);

#if defined(__GNUC__) && defined(__i386__)
static EXCEPTION_DISPOSITION __cdecl PluginCallHandler(IN EXCEPTION_RECORD *lpRecord, IN void *lpFrame, IN CONTEXT *lpContext, IN void * /*lpDispatcherContext*/)
{
	// Called again when the stack is unwound past the call, which isn't a crash
	if (lpRecord->ExceptionFlags & (EXCEPTION_UNWINDING | EXCEPTION_EXIT_UNWIND))
		return ExceptionContinueSearch;

	// Only the first crash is reported: if reporting it crashes too, we get here again, and the game just ends
	static LONG nReporting = 0;
	if (!InterlockedExchange(&nReporting, 1))
	{
		const PLUGINCALLFRAME *lpCall = (const PLUGINCALLFRAME *)lpFrame;
		ReportPluginCrash(lpCall->iPlugin, lpCall->lpszCall, lpRecord, lpContext);
	}

	// With the exception as the exit code, as Windows does for a crash
	TerminateProcess(GetCurrentProcess(), lpRecord->ExceptionCode);
	return ExceptionContinueSearch;
}
#endif

class CPluginCall
{
public:
	// iPlugin is the plugin's place in pPlugins, and lpszCall the name of the function called, which must stay valid
	CPluginCall(IN DWORD iPlugin, IN LPCSTR lpszCall)
	{
		m_frame.iPlugin = iPlugin;
		m_frame.lpszCall = lpszCall;
#if defined(__GNUC__) && defined(__i386__)
		NT_TIB *lpTib = (NT_TIB *)NtCurrentTeb();
		m_frame.record.Next = lpTib->ExceptionList;
		m_frame.record.Handler = (PEXCEPTION_ROUTINE)PluginCallHandler;
		lpTib->ExceptionList = &m_frame.record;
#endif
	}

	~CPluginCall()
	{
#if defined(__GNUC__) && defined(__i386__)
		((NT_TIB *)NtCurrentTeb())->ExceptionList = m_frame.record.Next;
#endif
	}

private:
	CPluginCall(const CPluginCall &);
	CPluginCall &operator=(const CPluginCall &);

	PLUGINCALLFRAME m_frame;
};

// Tells the plugins of the MPQs this thread has opened or closed. Call without g_csDataLock held.
static void TellMPQChanges()
{
	std::vector<MPQNOTICE> notices;
	const DWORD dwThreadID = GetCurrentThreadId();

	EnterCriticalSection(&g_csDataLock);
	for (std::vector<MPQNOTICE>::iterator it = pendingNotices.begin(); it != pendingNotices.end();)
	{
		if (it->dwThreadID == dwThreadID)
		{
			notices.push_back(*it);
			it = pendingNotices.erase(it);
		}
		else
			++it;
	}
	LeaveCriticalSection(&g_csDataLock);

	for (size_t i = 0; i < notices.size(); i++)
	{
		const OPENMPQ &mpq = notices[i].mpq;
		MPQDRAFTMPQINFO2 info;
		WriteMPQInfo((BYTE *)&info, sizeof(info), mpq.dwMPQID, mpq.dwKind, mpq.dwPriority, notices[i].dwPatchIndex, mpq.fileName);
		for (DWORD iCurPlugin = 0; iCurPlugin < nNumPlugins; iCurPlugin++)
		{
			CPluginCall call(iCurPlugin, "OnMPQChange");
			pPlugins[iCurPlugin]->OnMPQChange(notices[i].dwChange, &info);
		}
	}
}
HMODULE hPluginModules[MAX_MPQDRAFT_PLUGINS]; // Constant

// Function pointers and other Storm stuff - constant
// Storm goes by a few different names. Normally Storm.dll, but it has also been observed to be StormAE.dll (asserts enabled) and StormBE.dll in some beta builds.
LPCSTR lpszStormNames[] = {"Storm.dll", "StormAE.dll", "StormBE.dll", NULL};
// The name and handle of Storm in this porcess
LPCSTR lpszStormName = NULL; // Constant
HMODULE hStormDLL = NULL; // Constant

// Required functions - will always be patched if MPQs are to be loaded
// As Storm has function names stripped, we have to identify the functions we want to use by ordinal. These are the ones that are present in every version of Storm and, so far, have been observed to have invariant ordinals.
const DWORD nOpenArchiveOrd = 0x10A;
const DWORD nCloseArchiveOrd = 0xFC;

const DWORD nOpenFileExOrd = 0x10C;

// The functions themselves
SFileOpenArchivePtr SFileOpenArchive = NULL; // Constant
SFileCloseArchivePtr SFileCloseArchive = NULL; // Constant

SFileOpenFileExPtr SFileOpenFileEx = NULL; // Constant

// Used only to read the patch MPQs for plugins, so they aren't required, though every Storm seen so far has them
const DWORD nGetFileSizeOrd = 0x109;
const DWORD nReadFileOrd = 0x10D;
const DWORD nCloseFileOrd = 0xFD;

SFileGetFileSizePtr SFileGetFileSize = NULL; // Constant
SFileReadFilePtr SFileReadFile = NULL; // Constant
SFileCloseFilePtr SFileCloseFile = NULL; // Constant

HMODULE hKernel32 = NULL;	// Constant

// The User32 functions that show windows, which are hooked to tell new-style plugins of the game's first window
typedef HWND (WINAPI *CreateWindowExAPtr)(DWORD dwExStyle, LPCSTR lpClassName, LPCSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam);
typedef HWND (WINAPI *CreateWindowExWPtr)(DWORD dwExStyle, LPCWSTR lpClassName, LPCWSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam);
typedef BOOL (WINAPI *ShowWindowPtr)(HWND hWnd, int nCmdShow);

// Whether they're hooked: only if a plugin asks to be told of the window, so nothing changes for games run without such a plugin. Set once every plugin has loaded, so before any of the game's code runs, then constant.
BOOL bWatchWindows = FALSE;
HMODULE hUser32 = NULL;	// Constant
// The functions' true addresses, as they are in import tables
static FARPROC fnCreateWindowExA = NULL, fnCreateWindowExW = NULL, fnShowWindow = NULL;	// Constant
// Set once the plugins have been told of the game's first window, or it's too late to: the game is exiting
static LONG nGameWindowTold = 0;

// Non-required functions - if we can't get pointers, don't patch them!
// These functions are ones which are not present in every version of Storm. Thus we patch them if they're there, and ignore them if they're not.
const DWORD nLoadFileExOrd = 0x119;
// Blizzard did something really evil in Diablo II and Warcraft III: the ordinals of new functions in Storm got out of sync. Thus we have two sets of ordinals for this one - the initial value is the one for Warcraft III.
DWORD nLoadFileEx2Ord = 0x124;	// 0x122 for Diablo 2

const DWORD nOpenFileAsArchiveOrd = 0x125;
const DWORD nOpenPathAsArchiveOrd = 0x12C;

SFileLoadFileExPtr SFileLoadFileEx = NULL; // Constant
SFileLoadFileEx2Ptr SFileLoadFileEx2 = NULL; // Constant

SFileOpenFileAsArchivePtr SFileOpenFileAsArchive = NULL; // Constant
SFileOpenPathAsArchivePtr SFileOpenPathAsArchive = NULL; // Constant

static LONG WINAPI GameCrashFilter(IN EXCEPTION_POINTERS *lpPointers);
static LPTOP_LEVEL_EXCEPTION_FILTER pfnPreviousCrashFilter = NULL;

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

// For the log: what a Storm call put in one of its output parameters. After a failed call it may have written nothing, and the game may have passed NULL for one it doesn't want.
template <typename T>
static T OutputIfSet(BOOL bCallSucceeded, const T* lpOutput)
{
	return (bCallSucceeded && lpOutput) ? *lpOutput : T();
}

// SFileOpenArchive: the first of the Storm MPQ functions we need to patch. Really, we're not interested in changing the way this function operates, as opening MPQs (or closing them, for that matter), doesn't affect how MPQDraft works. We hook it to reload our MPQs if the host closed all of its MPQs, which unloaded ours, and then opens one again. Our MPQs are first loaded in MPQDraftInitialize. They used to wait for the host's first SFileOpenArchive, because on Windows 9x, MPQDraftInitialize could run before Storm's DllMain had been called, and MPQDraft no longer supports Windows 9x.
BOOL WINAPI PatchOpenArchive(IN LPCSTR lpFileName, IN DWORD dwMPQPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ)
{
	QDebugWriteEntry("PatchOpenArchive(\"%s\", %lu, 0x%lX, x)", lpFileName, dwMPQPriority, dwFlags);

	BOOL bRetVal;

	// As this touches writable patcher data, we need to synchronize access
	EnterCriticalSection(&g_csDataLock);

	// If this is the first MPQ and we need to load MPQs, do so now
	if (bLoadMPQs && hostMPQs.empty() && !bMPQsLoaded)
	{
		bRetVal = LoadPatchMPQs();
		QDebugWriteEntry("PatchOpenArchive : LoadPatchMPQs returned %d", bRetVal);

		if (!bRetVal)
		{
			ShowPatchMPQError();

			MPQDraftAbort();
		}
	}

	bRetVal = SFileOpenArchive(lpFileName, dwMPQPriority, dwFlags, lphMPQ);
	// What the plugins are told of below may change the error code, and the game gets Storm's
	const DWORD dwError = GetLastError();

	if (bRetVal)
		AddHostMPQ(*lphMPQ, MPQDRAFT_MPQ_FILE, dwMPQPriority, lpFileName);
	QDebugWriteEntry("PatchOpenArchive : SFileOpenArchive returned %d, handle %p; %d MPQs open", bRetVal, OutputIfSet(bRetVal, lphMPQ), (int)hostMPQs.size());

	LeaveCriticalSection(&g_csDataLock);
	TellMPQChanges();

	SetLastError(dwError);
	return bRetVal;
}

// SFileCloseArchive. This is hooked for exactly the same reason as SFileOpenArchive: so that we know when to close our MPQs.
BOOL WINAPI PatchCloseArchive(IN HANDLE hMPQ)
{
	QDebugWriteEntry("PatchCloseArchive(%p)", hMPQ);

	// Closed under the lock, so a plugin can't be reading from it through the server meanwhile
	EnterCriticalSection(&g_csDataLock);

	BOOL bRetVal = SFileCloseArchive(hMPQ);
	const DWORD dwError = GetLastError();

	if (bRetVal)
		RemoveHostMPQ(hMPQ);
	QDebugWriteEntry("PatchCloseArchive : SFileCloseArchive returned %d; %d open MPQs", bRetVal, (int)hostMPQs.size());

	LeaveCriticalSection(&g_csDataLock);
	TellMPQChanges();

	SetLastError(dwError);
	return bRetVal;
}

// NOTE: Always redirects (Redirect SFileOpenFileEx Calls)
// Our SFileOpenArchiveEx hook. As most of the work in MPQDraft is handled by Storm itself (we're kind of viral that way), we don't exactly need to do much here. However, this function optionally takes a handle to an MPQ; if there is one, it will only load the file from that archive, which would bypass our patch MPQs. Thus we need to make sure it doesn't do that.
BOOL WINAPI PatchOpenFileEx(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, IN DWORD dwSearchScope, OUT HANDLE *lphFile)
{
	QDebugWriteEntry("PatchOpenFileEx(%p, \"%s\", 0x%lX, x)", hMPQ, lpFileName, dwSearchScope);

	// Force it to use the priority chain
	BOOL bRetVal = SFileOpenFileEx(NULL, lpFileName, dwSearchScope, lphFile);

	QDebugWriteEntry("PatchOpenFileEx : SFileOpenFileEx returned %d, handle %p", bRetVal, OutputIfSet(bRetVal, lphFile));

	return bRetVal;
}

// SFileLoadFileEx hook. This is exactly the same thing we saw in SFileOpenFileEx.
BOOL WINAPI PatchLoadFileEx(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, OUT LPVOID *lplpFileData, OUT LPDWORD lpFileSize, DWORD dwParam5, IN DWORD dwSearchScope, DWORD dwParam7)
{
	QDebugWriteEntry("PatchLoadFileEx(%p, \"%s\", %p, %p, 0x%lX, %lu, 0x%lX)", hMPQ, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7);

	BOOL bRetVal = SFileLoadFileEx(NULL, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7);

	QDebugWriteEntry("PatchLoadFileEx : SFileLoadFileEx returned %d", bRetVal);
	if (bRetVal)
		QDebugWriteEntry("PatchLoadFileEx : File loaded at %p, file size %lu", OutputIfSet(bRetVal, lplpFileData), OutputIfSet(bRetVal, lpFileSize));

	return bRetVal;
}

// And one more time, in SFileLoadFileEx2
BOOL WINAPI PatchLoadFileEx2(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, OUT LPVOID *lplpFileData, OUT LPDWORD lpFileSize, DWORD dwParam5, IN DWORD dwSearchScope, DWORD dwParam7, DWORD dwParam8)
{
	QDebugWriteEntry("PatchLoadFileEx2(%p, \"%s\", %p, %p, 0x%lX, %lu, 0x%lX, 0x%lX)", hMPQ, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7, dwParam8);

	BOOL bRetVal = SFileLoadFileEx2(NULL, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7, dwParam8);

	QDebugWriteEntry("PatchLoadFileEx2 : SFileLoadFileEx2 returned %d", bRetVal);
	if (bRetVal)
		QDebugWriteEntry("PatchLoadFileEx2 : File loaded at %p, file size %lu", OutputIfSet(bRetVal, lplpFileData), OutputIfSet(bRetVal, lpFileSize));

	return bRetVal;
}

// SFileOpenFileAsArchive. This one is like a cross between SFileOpenArchive and SFileOpenFileEx. If we're in MPQD_EXTENDED_REDIR mode, we need to make sure it uses the priority chain. But we also need to check if we're opening the first archive, so that we can open our patch archives.
BOOL WINAPI PatchOpenFileAsArchive(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpszFileName, IN DWORD dwPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ)
{
	QDebugWriteEntry("PatchOpenFileAsArchive(%p, \"%s\", %lu, 0x%lX, x)", hMPQ, lpszFileName, dwPriority, dwFlags);

	BOOL bRetVal;

	EnterCriticalSection(&g_csDataLock);

	if (bLoadMPQs && hostMPQs.empty() && !bMPQsLoaded)
	{
		bRetVal = LoadPatchMPQs();
		QDebugWriteEntry("PatchOpenFileAsArchive : LoadPatchMPQs returned %d", bRetVal);

		if (!bRetVal)
		{
			ShowPatchMPQError();

			MPQDraftAbort();
		}
	}

	if (bRedirectReads)
		hMPQ = NULL;	// Search open MPQs
	bRetVal = SFileOpenFileAsArchive(hMPQ, lpszFileName, dwPriority, dwFlags, lphMPQ);
	const DWORD dwError = GetLastError();

	if (bRetVal)
		AddHostMPQ(*lphMPQ, MPQDRAFT_MPQ_IN_MPQ, dwPriority, lpszFileName);
	QDebugWriteEntry("PatchOpenFileAsArchive : SFileOpenFileAsArchive returned %d, handle %p; %d MPQs open", bRetVal, OutputIfSet(bRetVal, lphMPQ), (int)hostMPQs.size());

	LeaveCriticalSection(&g_csDataLock);
	TellMPQChanges();

	SetLastError(dwError);
	return bRetVal;
}

// SFileOpenPathAsArchive hook. Like PatchOpenFileAsArchive, it's always hooked, to see the archive open, and only uses the priority chain in MPQD_EXTENDED_REDIR mode. We don't need to deal with loading our MPQs, because this can't be the first archive open in a process - an archive has to be opened with one of the other two functions first.
BOOL WINAPI PatchOpenPathAsArchive(IN HANDLE hParentMPQ, IN LPCSTR lpszPath, IN DWORD nArchivePriority, DWORD dwUnused, OUT HANDLE *lphChildArchive)
{
	QDebugWriteEntry("PatchOpenPathAsArchive(%p, \"%s\", %lu, 0x%lX, x)", hParentMPQ, lpszPath, nArchivePriority, dwUnused);

	if (bRedirectReads)
		hParentMPQ = NULL;	// Search open MPQs
	BOOL bRetVal = SFileOpenPathAsArchive(hParentMPQ, lpszPath, nArchivePriority, dwUnused, lphChildArchive);
	const DWORD dwError = GetLastError();

	EnterCriticalSection(&g_csDataLock);

	if (bRetVal)
		AddHostMPQ(*lphChildArchive, MPQDRAFT_MPQ_PATH, nArchivePriority, lpszPath);
	QDebugWriteEntry("PatchOpenPathAsArchive : SFileOpenPathAsArchive returned %d, handle %p; %d MPQs open", bRetVal, OutputIfSet(bRetVal, lphChildArchive), (int)hostMPQs.size());

	LeaveCriticalSection(&g_csDataLock);
	TellMPQChanges();

	SetLastError(dwError);
	return bRetVal;
}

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
  LPSTARTUPINFO lpStartupInfo,			   // startup information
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
	const DWORD nChildShunts = bIsTargetProgram && nShuntRemaining > 0 ? nShuntRemaining - 1 : nShuntRemaining;
	BOOL bRetVal = CreateAndPatchProcess(lpApplicationName, lpszCommandLine, lpProcessAttributes, lpThreadAttributes, bInheritHandles, dwCreationFlags | CREATE_SUSPENDED, lpEnvironment, lpCurrentDirectory, lpStartupInfo, lpProcessInformation, hPatchContext, hRunning, nChildShunts, nProcessDepth + 1, nEarlierTargets + (bIsThisPatchTarget ? 1 : 0), szOwnPath, (LPPATCHERENTRYPOINT)MPQDraftInitialize);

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
	for (DWORD iCurPlugin = 0; iCurPlugin < nNumPlugins; iCurPlugin++)
	{
		CPluginCall call(iCurPlugin, "OnGameWindow");
		pPlugins[iCurPlugin]->OnGameWindow(hWnd);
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

// The most hooks PatchModuleFunctions puts in: 7 in Kernel32, 7 in Storm and 3 in User32
#define MAX_IMPORT_HOOKS 17

// The hooks to put in import tables in one pass, with their names for the log
struct IMPORTHOOKLIST
{
	IMPORTHOOK hooks[MAX_IMPORT_HOOKS];
	LPCSTR lpszNames[MAX_IMPORT_HOOKS];
	DWORD nHooks;
};

static void AddImportHook(IN OUT IMPORTHOOKLIST &list, IN HMODULE hExportModule, IN LPCSTR lpszName, IN FARPROC pfnOldFunction, IN FARPROC pfnNewFunction)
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
static void PatchImportHooks(IN HMODULE hModule, IN OUT IMPORTHOOKLIST &list, IN LPCSTR lpszCaller)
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
static void AddWindowHooks(IN OUT IMPORTHOOKLIST &list)
{
	HMODULE hUser32 = GetModuleHandle("User32.dll");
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
static BOOL FindWindowFunctions()
{
	if (fnCreateWindowExA && fnCreateWindowExW && fnShowWindow)
		return TRUE;

	HMODULE hFound = GetModuleHandle("User32.dll");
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

static void WatchForGameWindow()
{
	BOOL bWanted = FALSE;
	for (DWORD iCurPlugin = 0; iCurPlugin < nNumPlugins; iCurPlugin++)
		bWanted = bWanted || pPlugins[iCurPlugin]->WantsGameWindow();
	if (!bWanted)
		return;

	if (!FindWindowFunctions())
		return;

	bWatchWindows = TRUE;
	PatchWindowFunctions(GetModuleHandle(NULL));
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
	for (long iCurPlugin = (long)nNumPlugins - 1; iCurPlugin >= 0; iCurPlugin--)
	{
		QDebugWriteEntry("NotifyPluginsOfGameExit : Plugin slot %ld", iCurPlugin);
		CPluginCall call((DWORD)iCurPlugin, "OnGameExit");
		pPlugins[iCurPlugin]->OnGameExit();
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
	bTellMPQChanges = FALSE;
	pendingNotices.clear();
	LeaveCriticalSection(&g_csDataLock);

	// Before the patch MPQs close, so plugins can still read them, and outside the lock, so a plugin can't deadlock against a game thread holding it
	NotifyPluginsOfGameExit();

	ReportStormNeverLoaded();

	// Goodnight, world
	ExitProcess(nExitCode);
}

// A game that didn't have Storm when it started may load it with LoadLibrary, itself or as a DLL another one imports. Once it's there, it's watched as if it had been there from the start, and our MPQs are loaded, at the latest before the DLL that loaded it gets to run any of its code.
static void LocateLateStorm()
{
	EnterCriticalSection(&g_csDataLock);
	if (!bStormPending || !LocateStorm())
	{
		LeaveCriticalSection(&g_csDataLock);
		return;
	}
	bStormPending = FALSE;

	BOOL bRetVal = GetFunctionPointers();
	QDebugWriteEntry("LocateLateStorm : GetFunctionPointers returned %d", bRetVal);
	if (!bRetVal)
	{
		LeaveCriticalSection(&g_csDataLock);
		if (bLoadMPQs)
		{
			FatalGameError("The game does not appear to use MPQs, so the MPQs of the mod can't be loaded in it.");
			MPQDraftAbort();
		}
		return;
	}

	// The function pointers first, as the hooks only go by bWatchStorm
	bWatchStorm = TRUE;

	if (bLoadMPQs)
	{
		bRetVal = LoadPatchMPQs();
		QDebugWriteEntry("LocateLateStorm : LoadPatchMPQs returned %d", bRetVal);
		if (!bRetVal)
		{
			ShowPatchMPQError();
			MPQDraftAbort();
		}
	}
	LeaveCriticalSection(&g_csDataLock);
	TellMPQChanges();

	if (bLoadMPQs && bIsThisPatchTarget)
		WriteGameNote(GAME_NOTE_PATCHED);
}

// Whether the game ended without ever loading Storm, so our MPQs never were. Reported as the game exits.
static void ReportStormNeverLoaded()
{
	EnterCriticalSection(&g_csDataLock);
	const BOOL bNeverLoaded = bStormPending && bLoadMPQs;
	LeaveCriticalSection(&g_csDataLock);

	if (bNeverLoaded)
		FatalGameError("The game does not appear to use MPQs, so the MPQs of the mod couldn't be loaded in it.");
}

// Patches a DLL the game or a plugin has just loaded, so that it goes through our hooked MPQ functions too, as do the DLLs it imports
static void PatchLoadedModule(IN HMODULE hModule)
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
	if (nHookedFunctions)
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
	if (bWatchStorm)
	{
		// Ensure it's a Storm ordinal
		if ((hModule == hStormDLL) && bIsOrdinal)
		{
			if (dwOrdinal == nOpenArchiveOrd)
				return FunctionCast<FARPROC>(PatchOpenArchive);
			if (dwOrdinal == nCloseArchiveOrd)
				return FunctionCast<FARPROC>(PatchCloseArchive);

			// Not every Storm has the functions below. If this one doesn't, the game must be told, as our hooks would have nothing to call.
			if (dwOrdinal == nOpenFileAsArchiveOrd && SFileOpenFileAsArchive)
				return FunctionCast<FARPROC>(PatchOpenFileAsArchive);
			if (dwOrdinal == nOpenPathAsArchiveOrd && SFileOpenPathAsArchive)
				return FunctionCast<FARPROC>(PatchOpenPathAsArchive);

			// Catch the extended ones if necessary
			if (bRedirectReads)
			{
				if (dwOrdinal == nOpenFileExOrd)
					return FunctionCast<FARPROC>(PatchOpenFileEx);

				if (dwOrdinal == nLoadFileExOrd && SFileLoadFileEx)
					return FunctionCast<FARPROC>(PatchLoadFileEx);
				if (dwOrdinal == nLoadFileEx2Ord && SFileLoadFileEx2)
					return FunctionCast<FARPROC>(PatchLoadFileEx2);
			}
		}
	}

	// Finally, check if it's one of our Kernel32 hooks. These are looked up by name, and an ordinal isn't a string that can be compared.
	if ((hModule == hKernel32) && !bIsOrdinal)
	{
		// Only where the game is patched in the processes it starts, as with the import table
		if (!_stricmp(lpProcName, "CreateProcessA") && !bNoSpawning)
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

// Opens one patch MPQ with Storm. On failure, the error is Storm's, from GetLastError.
static BOOL OpenPatchMPQ(IN LPCSTR lpszMPQName, IN DWORD dwPriority, OUT HANDLE *lphMPQ)
{
	// The 2 flag tells Storm that asynchronous (overlapped) I/O should be allowed for this archive. This can potentially slow things down for archives that don't need to support asynchronous reads, but we can't really tell how our MPQs will be used, so we have to set if for all of our MPQs.
	if (SFileOpenArchive(lpszMPQName, dwPriority, 2, lphMPQ))
		return TRUE;

	// The Storm of StarCraft 1.05 to 1.07 and Brood War 1.05 to 1.07 refuses every flag with this error, as if the MPQ had to be on a disc that isn't there, and opens the MPQ without flags. Only then, as later Storms have only been tried with the flag.
	if (GetLastError() != ERROR_INVALID_DRIVE)
		return FALSE;

	QDebugWriteEntry("OpenPatchMPQ : Storm refused the flag for \"%s\"; trying without", lpszMPQName);
	return SFileOpenArchive(lpszMPQName, dwPriority, 0, lphMPQ);
}

// The patch MPQ that LoadPatchMPQs couldn't load, and Storm's error for it
static LPCSTR lpszFailedPatchMPQ = NULL;
static DWORD dwFailedPatchMPQError = ERROR_SUCCESS;

// Tells the user which patch MPQ couldn't be loaded, and why, after LoadPatchMPQs has failed
void ShowPatchMPQError()
{
	FatalGameError(describeMPQLoadError(lpszFailedPatchMPQ ? lpszFailedPatchMPQ : "", dwFailedPatchMPQError, SystemMessage(dwFailedPatchMPQError)));
}

// Loads the patch MPQs and saves their handles in the global variables
BOOL LoadPatchMPQs()
{
	QDebugWriteEntry("LoadPatchMPQs()");

	assert(!bMPQsLoaded);
	assert(!nOpenPatchMPQs);
	assert(SFileOpenArchive);

	LPCSTR lpszMPQName = (LPCSTR)lpPatchContext + lpPatchContext->dwMPQNamesOffset;
	for (DWORD dwCurMPQ = 0; dwCurMPQ < lpPatchContext->nPatchMPQs; dwCurMPQ++)
	{
		HANDLE hMPQ;

		// Load the MPQ. What makes MPQDraft so elegant is the fact that we can preempt other MPQs simply by setting a high priority for the MPQ. That way, Storm will automatically read from our MPQs before looking at the game's own MPQs. Notice that we're giving highest priority to the ones last in the list of MPQs to load; this is more or less arbitrary.
		BOOL bRetVal = OpenPatchMPQ(lpszMPQName, PatchMPQPriority(dwCurMPQ), &hMPQ);
		QDebugWriteEntry("LoadPatchMPQs : SFileOpenArchive returned %d for \"%s\", handle %p", bRetVal, lpszMPQName, hMPQ);

		if (!bRetVal)
		{
			dwFailedPatchMPQError = GetLastError();
			lpszFailedPatchMPQ = lpszMPQName;
			QDebugWriteEntry("LoadPatchMPQs : \"%s\" could not be loaded, error %lu", lpszMPQName, dwFailedPatchMPQError);
			return FALSE;
		}

		hOpenPatchMPQs[nOpenPatchMPQs] = hMPQ;
		dwPatchMPQIDs[nOpenPatchMPQs] = dwNextMPQID++;
		NoteMPQChange(MPQDRAFT_MPQ_OPENED, DescribePatchMPQ(nOpenPatchMPQs), nOpenPatchMPQs);
		nOpenPatchMPQs++;

		lpszMPQName += MPQDRAFT_MAX_PATH;
	}

	bMPQsLoaded = TRUE;

	return TRUE;
}

// Reads a file from one MPQ only, as Server2ReadMPQFile. Returns a Windows error code, or ERROR_SUCCESS.
static DWORD ReadFileFromMPQ(IN HANDLE hMPQ, IN LPCSTR lpszFileName, OUT LPVOID lpBuffer, IN DWORD nBufferSize, OUT LPDWORD lpnFileSize)
{
	// Given an MPQ, Storm looks in that MPQ only. These are the real Storm functions, not our hooks, which would search every MPQ.
	HANDLE hFile = NULL;
	if (!SFileOpenFileEx(hMPQ, lpszFileName, 0, &hFile))
		return ERROR_FILE_NOT_FOUND;

	DWORD dwError = ERROR_SUCCESS;
	const DWORD nFileSize = SFileGetFileSize(hFile, NULL);
	if (nFileSize == INVALID_FILE_SIZE)
		dwError = ERROR_READ_FAULT;
	else
	{
		*lpnFileSize = nFileSize;
		if (lpBuffer && nFileSize > nBufferSize)
			dwError = ERROR_INSUFFICIENT_BUFFER;
		else if (lpBuffer && nFileSize)
		{
			DWORD nRead = 0;
			if (!SFileReadFile(hFile, lpBuffer, nFileSize, &nRead, NULL) || nRead != nFileSize)
				dwError = ERROR_READ_FAULT;
		}
	}

	SFileCloseFile(hFile);
	return dwError;
}

// Every open MPQ, for new-style plugins. They hold g_csDataLock while using an MPQ, so it can't close meanwhile: PatchCloseArchive and PatchExitProcess close MPQs under it.

// Writes an open MPQ in the form plugins are given it, to cbMPQInfo bytes at lpInfo
static void WriteMPQInfo(OUT BYTE *lpInfo, IN DWORD cbMPQInfo, IN DWORD dwMPQID, IN DWORD dwKind, IN DWORD dwPriority, IN DWORD dwPatchIndex, IN const std::string &fileName)
{
	memset(lpInfo, 0, cbMPQInfo);
	MPQDRAFTMPQINFO2 *lpMPQ = (MPQDRAFTMPQINFO2 *)lpInfo;
	lpMPQ->dwMPQID = dwMPQID;
	lpMPQ->dwKind = dwKind;
	lpMPQ->dwPriority = dwPriority;
	lpMPQ->dwPatchIndex = dwPatchIndex;

	// Names come from the system code page, so they fit unless the game opened one by a name longer than any path. Such a name is cut short, without splitting a character.
	size_t nLength = fileName.length();
	if (nLength >= MPQDRAFT_MAX_PATH_UTF8)
	{
		nLength = MPQDRAFT_MAX_PATH_UTF8 - 1;
		while (nLength && ((unsigned char)fileName[nLength] & 0xC0) == 0x80)
			nLength--;
	}
	memcpy(lpMPQ->szFileName, fileName.data(), nLength);
	lpMPQ->szFileName[nLength] = '\0';
}

static BOOL WINAPI Server2GetOpenMPQs(IN const MPQDRAFTSERVER2 *lpServer, OUT MPQDRAFTMPQINFO2 *lpMPQs, IN DWORD cbMPQInfo, IN DWORD nMaxMPQs, OUT LPDWORD lpnMPQs)
{
	if (!FindServer2(lpServer) || !lpnMPQs || (lpMPQs && cbMPQInfo < MPQDRAFTMPQINFO2_SIZE_V1))
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	EnterCriticalSection(&g_csDataLock);

	// The patch MPQs, then the host's, each in the order they were opened, so in the order of their IDs
	std::vector<const OPENMPQ *> order;
	std::vector<OPENMPQ> patchMPQs(nOpenPatchMPQs);
	for (DWORD i = 0; i < nOpenPatchMPQs; i++)
	{
		patchMPQs[i] = DescribePatchMPQ(i);
		order.push_back(&patchMPQs[i]);
	}
	for (size_t i = 0; i < hostMPQs.size(); i++)
		order.push_back(&hostMPQs[i]);

	// The highest priority first, and those with the same priority in the order they were opened
	std::stable_sort(order.begin(), order.end(), [](const OPENMPQ *a, const OPENMPQ *b) {
		return a->dwPriority != b->dwPriority ? a->dwPriority > b->dwPriority : a->dwMPQID < b->dwMPQID;
	});

	*lpnMPQs = (DWORD)order.size();
	DWORD dwError = ERROR_SUCCESS;
	if (lpMPQs && order.size() > nMaxMPQs)
		dwError = ERROR_INSUFFICIENT_BUFFER;
	else if (lpMPQs)
	{
		for (size_t i = 0; i < order.size(); i++)
		{
			const OPENMPQ *lpMPQ = order[i];
			const DWORD dwPatchIndex = lpMPQ->dwKind == MPQDRAFT_MPQ_PATCH ? (DWORD)(lpMPQ - &patchMPQs[0]) : MPQDRAFT_NOT_A_PATCH_MPQ;
			WriteMPQInfo((BYTE *)lpMPQs + i * cbMPQInfo, cbMPQInfo, lpMPQ->dwMPQID, lpMPQ->dwKind, lpMPQ->dwPriority, dwPatchIndex, lpMPQ->fileName);
		}
	}

	LeaveCriticalSection(&g_csDataLock);

	SetLastError(dwError);
	return dwError == ERROR_SUCCESS;
}

// The handle of the open MPQ with that ID, or NULL. Call with g_csDataLock held.
static HANDLE FindOpenMPQ(IN DWORD dwMPQID)
{
	if (!dwMPQID)
		return NULL;
	for (DWORD i = 0; i < nOpenPatchMPQs; i++)
	{
		if (dwPatchMPQIDs[i] == dwMPQID)
			return hOpenPatchMPQs[i];
	}
	for (size_t i = 0; i < hostMPQs.size(); i++)
	{
		if (hostMPQs[i].dwMPQID == dwMPQID)
			return hostMPQs[i].hMPQ;
	}
	return NULL;
}

static BOOL WINAPI Server2ReadMPQFile(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwMPQID, IN LPCSTR lpszFileName, OUT LPVOID lpBuffer, IN DWORD nBufferSize, OUT LPDWORD lpnFileSize)
{
	if (!FindServer2(lpServer) || !lpszFileName || !lpnFileSize)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	std::string ansiName;
	if (!utf8ToAnsi(lpszFileName, ansiName))
	{
		SetLastError(ERROR_FILE_NOT_FOUND);
		return FALSE;
	}

	EnterCriticalSection(&g_csDataLock);

	DWORD dwError;
	const HANDLE hMPQ = FindOpenMPQ(dwMPQID);
	if (!hMPQ)
		dwError = ERROR_INVALID_PARAMETER;
	else if (!SFileGetFileSize || !SFileReadFile || !SFileCloseFile)
		dwError = ERROR_CALL_NOT_IMPLEMENTED;
	else
		dwError = ReadFileFromMPQ(hMPQ, ansiName.c_str(), lpBuffer, nBufferSize, lpnFileSize);

	LeaveCriticalSection(&g_csDataLock);

	QDebugWriteEntry("Server2ReadMPQFile : MPQ ID %lu, \"%s\", error %lu", dwMPQID, ansiName.c_str(), dwError);
	SetLastError(dwError);
	return dwError == ERROR_SUCCESS;
}

// What new-style plugins are told they're used with, through their servers. Set up by DescribeGame, then constant. The strings mustn't move once pointed to.
// Never freed, like hostMPQs, as a plugin's hook can still read them, or call Report or GetPluginInterface, after this DLL is unloaded.
struct PLUGINTEXT
{
	std::string id, name, version;
	std::vector<PluginSetting> settings;
};
static std::string &gameName = *new std::string, &targetPath = *new std::string, &gameVersion = *new std::string, &parentPath = *new std::string;
static std::vector<PLUGINTEXT> &pluginTexts = *new std::vector<PLUGINTEXT>;
static std::vector<MPQDRAFTPLUGININFO2> &pluginInfos = *new std::vector<MPQDRAFTPLUGININFO2>;

// Describes each plugin among the modules from its description resource, which doesn't run it, in the language plugins are told there, where the plugin has it in that. Old-style plugins have none, so theirs are empty.
static void DescribePlugins(IN const MPQDRAFTPLUGINMODULE *lpModules, IN DWORD nModules, IN DWORD dwWhere, OUT std::vector<PLUGINTEXT> &texts)
{
	for (DWORD iModule = 0; iModule < nModules; iModule++)
	{
		if (!lpModules[iModule].bExecute)
			continue;

		PLUGINTEXT text;
		bool bFound = false;
		std::string descriptionText, error;
		PluginDescription description;
		if (ReadPluginDescriptionText(lpModules[iModule].szModuleFileName, bFound, descriptionText) && bFound
			&& ParsePluginDescription(descriptionText, GetMPQDraftVersion(), description, error))
		{
			description = LocalizePluginDescription(description, GetPluginLanguage(dwWhere));
			text.id = description.id;
			text.name = description.name;
			text.version = description.version;
			text.settings = description.settings;
		}
		texts.push_back(text);
	}
}

// Finds out what new-style plugins are told they're used with, before any plugin runs. Plugins are described from their description resources, which doesn't run them. Old-style plugins have none, so they're only known by their place in the list.
static void DescribeGame(IN const MPQDRAFTPLUGINMODULE *lpModules, IN DWORD nModules)
{
	char szProgram[MPQDRAFT_MAX_PATH] = "";
	GetModuleFileNameA(NULL, szProgram, sizeof(szProgram));
	szProgram[sizeof(szProgram) - 1] = '\0';
	targetPath = ansiToUtf8(szProgram);
	gameName = gameForProgram(szProgram);
	gameVersion = getProgramVersion(szProgram);
	parentPath = ansiToUtf8(szParentPath);

	DescribePlugins(lpModules, nModules, MPQDRAFT_HOST_GAME, pluginTexts);

	for (size_t i = 0; i < pluginTexts.size(); i++)
	{
		MPQDRAFTPLUGININFO2 info = { pluginTexts[i].id.c_str(), pluginTexts[i].name.c_str(), pluginTexts[i].version.c_str() };
		pluginInfos.push_back(info);
	}

	QDebugWriteEntry("DescribeGame : Game \"%s\", version \"%s\", %d plugins", gameName.c_str(), gameVersion.c_str(), (int)pluginInfos.size());
}

/*
	The hooks plugins make through their servers, with MPQDRAFTSERVER2::HookFunction.

	For each function hooked there's a chain: the hooks, in the order they were made, each calling the one before it, and below the first, our own hook for that function if we have one, or else the real function. An import table gets the last hook, the top of the chain, except in a plugin's own DLL, which gets what that plugin's hook was told to call, so that a plugin's own calls don't come back to its hook. Hooks are never removed, so what a hook calls never changes.

	Import tables are matched by value, as ours are: an entry that holds any function of a chain is that chain's. That's why a hook can only be on one function. It also means the order things are patched in doesn't matter. PatchModuleFunctions puts our hooks in place of the real functions, and ApplyPluginHooks then puts the plugins' in place of ours, in every module in the process, whichever of them it's been through before.

	The table only grows, and an entry is complete before the count that covers it is raised, so it's read without a lock: from GetProcAddress, and when the game loads a DLL, either of which may happen in a DllMain, under the loader lock. g_csHookLock is only held while a hook is added. Adding one bumps nHookVersion, and ApplyPluginHooks starts over if that changes under it, as it may have put back an older hook over the new one.
*/
#define MAX_HOOKED_FUNCTIONS 256

struct PLUGINHOOK
{
	DWORD iPlugin;			// The plugin's place in pPlugins
	FARPROC pfnHook;
	FARPROC pfnOriginal;	// What the hook calls: the hook before it, or pfnBase
};

struct HOOKEDFUNCTION
{
	HMODULE hExporter;		// The DLL the function is in
	FARPROC pfnReal;		// The function itself
	FARPROC pfnBase;		// Our own hook for it, or pfnReal
	PLUGINHOOK hooks[MAX_MPQDRAFT_PLUGINS];	// A plugin can hook a function once
	volatile LONG nHooks;
};

static HOOKEDFUNCTION hookedFunctions[MAX_HOOKED_FUNCTIONS];
static volatile LONG nHookVersion = 0;

// The hook we have on a function ourselves, or NULL, as PatchModuleFunctions puts them in import tables. The functions that show windows are the exception: they're only hooked there if a plugin wants to be told of the game's window, which isn't known until every plugin has loaded, and a plugin may make its hook before that. So their chains always go through ours, which do nothing until then.
static FARPROC OwnHookFor(IN FARPROC pfnReal)
{
	if (hKernel32)
	{
		if (pfnReal == GetProcAddress(hKernel32, "LoadLibraryA"))
			return FunctionCast<FARPROC>(PatchLoadLibraryA);
		if (pfnReal == GetProcAddress(hKernel32, "LoadLibraryW"))
			return FunctionCast<FARPROC>(PatchLoadLibraryW);
		if (pfnReal == GetProcAddress(hKernel32, "LoadLibraryExA"))
			return FunctionCast<FARPROC>(PatchLoadLibraryExA);
		if (pfnReal == GetProcAddress(hKernel32, "LoadLibraryExW"))
			return FunctionCast<FARPROC>(PatchLoadLibraryExW);
		if (pfnReal == GetProcAddress(hKernel32, "GetProcAddress"))
			return FunctionCast<FARPROC>(PatchGetProcAddress);
		if (pfnReal == GetProcAddress(hKernel32, "ExitProcess"))
			return FunctionCast<FARPROC>(PatchExitProcess);
		if (pfnReal == GetProcAddress(hKernel32, "CreateProcessA") && !bNoSpawning)
			return FunctionCast<FARPROC>(PatchCreateProcessA);
	}

	if (bWatchStorm)
	{
		if (pfnReal == FunctionCast<FARPROC>(SFileOpenArchive))
			return FunctionCast<FARPROC>(PatchOpenArchive);
		if (pfnReal == FunctionCast<FARPROC>(SFileCloseArchive))
			return FunctionCast<FARPROC>(PatchCloseArchive);
		if (bRedirectReads)
		{
			if (pfnReal == FunctionCast<FARPROC>(SFileOpenFileEx))
				return FunctionCast<FARPROC>(PatchOpenFileEx);
			if (SFileLoadFileEx && pfnReal == FunctionCast<FARPROC>(SFileLoadFileEx))
				return FunctionCast<FARPROC>(PatchLoadFileEx);
			if (SFileLoadFileEx2 && pfnReal == FunctionCast<FARPROC>(SFileLoadFileEx2))
				return FunctionCast<FARPROC>(PatchLoadFileEx2);
		}
		if (SFileOpenPathAsArchive && pfnReal == FunctionCast<FARPROC>(SFileOpenPathAsArchive))
			return FunctionCast<FARPROC>(PatchOpenPathAsArchive);
		if (SFileOpenFileAsArchive && pfnReal == FunctionCast<FARPROC>(SFileOpenFileAsArchive))
			return FunctionCast<FARPROC>(PatchOpenFileAsArchive);
	}

	if (FindWindowFunctions())
	{
		if (pfnReal == fnCreateWindowExA)
			return FunctionCast<FARPROC>(PatchCreateWindowExA);
		if (pfnReal == fnCreateWindowExW)
			return FunctionCast<FARPROC>(PatchCreateWindowExW);
		if (pfnReal == fnShowWindow)
			return FunctionCast<FARPROC>(PatchShowWindow);
	}

	return NULL;
}

// Whether the function is the real one, our hook, or one of the plugins' hooks
static BOOL IsInHookChain(IN const HOOKEDFUNCTION &function, IN FARPROC pfn)
{
	if (pfn == function.pfnReal || pfn == function.pfnBase)
		return TRUE;

	const LONG nHooks = function.nHooks;
	for (LONG i = 0; i < nHooks; i++)
	{
		if (pfn == function.hooks[i].pfnHook)
			return TRUE;
	}
	return FALSE;
}

// What a module should have for the function in its import table, and get from GetProcAddress
static FARPROC HookForModule(IN const HOOKEDFUNCTION &function, IN HMODULE hModule)
{
	const LONG nHooks = function.nHooks;
	for (LONG i = 0; i < nHooks; i++)
	{
		const DWORD iPlugin = function.hooks[i].iPlugin;
		if (hModule && iPlugin < MAX_MPQDRAFT_PLUGINS && hPluginModules[iPlugin] == hModule)
			return function.hooks[i].pfnOriginal;
	}
	return nHooks ? function.hooks[nHooks - 1].pfnHook : function.pfnBase;
}

static FARPROC FindPluginHook(IN HMODULE hExporter, IN FARPROC pfnReal, IN void *lpCaller)
{
	const LONG nFunctions = nHookedFunctions;
	for (LONG i = 0; i < nFunctions; i++)
	{
		const HOOKEDFUNCTION &function = hookedFunctions[i];
		if (function.hExporter != hExporter || function.pfnReal != pfnReal)
			continue;

		MEMORY_BASIC_INFORMATION mbi;
		HMODULE hCaller = lpCaller && VirtualQuery(lpCaller, &mbi, sizeof(mbi)) ? (HMODULE)mbi.AllocationBase : NULL;
		return HookForModule(function, hCaller);
	}
	return NULL;
}

// What ApplyPluginHooksToModule's visitor works with
struct PLUGINHOOKWALK
{
	HMODULE hModule;	// The module whose import table it is
	LONG nFunctions;	// How many of hookedFunctions to go by
};

// Most DLLs a module imports have no hooked functions
static BOOL PluginHooksWantModule(IN void *lpContext, IN HMODULE hExporter)
{
	const PLUGINHOOKWALK &walk = *(const PLUGINHOOKWALK *)lpContext;
	for (LONG i = 0; i < walk.nFunctions; i++)
	{
		if (hExporter && hookedFunctions[i].hExporter == hExporter)
			return TRUE;
	}
	return FALSE;
}

static BOOL PluginHooksReplace(IN void *lpContext, IN HMODULE hExporter, IN FARPROC pfnCurrent, OUT FARPROC *lppfnNew)
{
	const PLUGINHOOKWALK &walk = *(const PLUGINHOOKWALK *)lpContext;
	for (LONG i = 0; i < walk.nFunctions; i++)
	{
		const HOOKEDFUNCTION &function = hookedFunctions[i];
		if (function.hExporter != hExporter || !IsInHookChain(function, pfnCurrent))
			continue;

		*lppfnNew = HookForModule(function, walk.hModule);
		return TRUE;
	}
	return FALSE;
}

// Puts the hooks into one module's import table
static void ApplyPluginHooksToModule(IN HMODULE hModule)
{
	PLUGINHOOKWALK walk = { hModule, nHookedFunctions };
	const IMPORTVISITOR visitor = { PluginHooksWantModule, PluginHooksReplace, &walk };
	PatchImportTable(hModule, &visitor);
}

static void ApplyPluginHooks()
{
	if (!nHookedFunctions)
		return;

	// Our own calls aren't hooked
	HMODULE hThisDLL = NULL;
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&ApplyPluginHooks, &hThisDLL);

	for (int nTries = 0; nTries < 8; nTries++)
	{
		const LONG nVersion = nHookVersion;

		// The list of modules can't always be had while one is being loaded or unloaded on another thread
		HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
		if (hSnapshot == INVALID_HANDLE_VALUE)
		{
			Sleep(1);
			continue;
		}

		MODULEENTRY32 module;
		module.dwSize = sizeof(module);
		for (BOOL bMore = Module32First(hSnapshot, &module); bMore; bMore = Module32Next(hSnapshot, &module))
		{
			if (module.hModule != hThisDLL)
				ApplyPluginHooksToModule(module.hModule);
		}
		CloseHandle(hSnapshot);

		if (nVersion == nHookVersion)
			return;
	}
}

static BOOL WINAPI Server2HookFunction(IN const MPQDRAFTSERVER2 *lpServer, IN LPCSTR lpszModule, IN LPCSTR lpszFunction, IN void *lpHook, OUT void **lplpOriginal)
{
	const PLUGINSERVER2ENTRY *lpEntry = FindServer2(lpServer);
	if (!lpEntry || !lpszModule || !lpszFunction || !lpHook || !lplpOriginal)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	HMODULE hExporter = GetModuleHandleA(lpszModule);
	if (!hExporter)
	{
		SetLastError(ERROR_MOD_NOT_FOUND);
		return FALSE;
	}

	FARPROC pfnReal = GetProcAddress(hExporter, lpszFunction);
	if (!pfnReal)
	{
		SetLastError(ERROR_PROC_NOT_FOUND);
		return FALSE;
	}

	// The servers are in the order of the plugins
	const DWORD iPlugin = (DWORD)(lpEntry - PluginServers2);
	DWORD dwError = ERROR_SUCCESS;

	EnterCriticalSection(&g_csHookLock);

	HOOKEDFUNCTION *lpFunction = NULL;
	for (LONG i = 0; i < nHookedFunctions; i++)
	{
		HOOKEDFUNCTION &function = hookedFunctions[i];
		const BOOL bThisOne = function.hExporter == hExporter && function.pfnReal == pfnReal;
		if (bThisOne)
			lpFunction = &function;

		for (LONG iHook = 0; iHook < function.nHooks; iHook++)
		{
			if (bThisOne && function.hooks[iHook].iPlugin == iPlugin)
				dwError = ERROR_ALREADY_EXISTS;
			// Import tables are matched by value, so a hook in two chains couldn't be told apart
			else if (function.hooks[iHook].pfnHook == (FARPROC)lpHook && !dwError)
				dwError = ERROR_INVALID_PARAMETER;
		}
	}

	if (!dwError && !lpFunction && nHookedFunctions >= MAX_HOOKED_FUNCTIONS)
		dwError = ERROR_NOT_ENOUGH_MEMORY;

	if (!dwError)
	{
		const BOOL bNew = !lpFunction;
		if (bNew)
		{
			lpFunction = &hookedFunctions[nHookedFunctions];
			lpFunction->hExporter = hExporter;
			lpFunction->pfnReal = pfnReal;
			FARPROC pfnOwn = OwnHookFor(pfnReal);
			lpFunction->pfnBase = pfnOwn ? pfnOwn : pfnReal;
			lpFunction->nHooks = 0;
		}

		PLUGINHOOK &hook = lpFunction->hooks[lpFunction->nHooks];
		hook.iPlugin = iPlugin;
		hook.pfnHook = (FARPROC)lpHook;
		hook.pfnOriginal = lpFunction->nHooks ? lpFunction->hooks[lpFunction->nHooks - 1].pfnHook : lpFunction->pfnBase;

		// Before the hook can be called
		*lplpOriginal = (void *)hook.pfnOriginal;

		InterlockedIncrement(&lpFunction->nHooks);
		if (bNew)
			InterlockedIncrement(&nHookedFunctions);
		InterlockedIncrement(&nHookVersion);

		QDebugWriteEntry("Server2HookFunction : Plugin slot %lu hooked %p in module %p with %p, above %p", iPlugin, pfnReal, hExporter, lpHook, hook.pfnOriginal);
		ApplyPluginHooks();
	}

	LeaveCriticalSection(&g_csHookLock);

	SetLastError(dwError);
	return dwError == ERROR_SUCCESS;
}

/*
	The interfaces plugins provide for each other, with MPQDRAFTSERVER2::ProvideInterface, and get with GetPluginInterface. We only keep the pointers, by the plugin's place in the list and the version it gave.

	As with the hooks, a plugin's list only grows, and an entry is complete before the count that covers it is raised, so it's read without a lock: a plugin may ask from one of its hooks, which may be called under the loader lock. g_csDataLock is only held while an interface is added.
*/
#define MAX_PLUGIN_INTERFACES 32

struct PLUGININTERFACE
{
	DWORD dwVersion;
	void *lpInterface;
};

struct PLUGININTERFACES
{
	PLUGININTERFACE interfaces[MAX_PLUGIN_INTERFACES];
	volatile LONG nInterfaces;
};

static PLUGININTERFACES pluginInterfaces[MAX_MPQDRAFT_PLUGINS];

// The interface a plugin has provided in that version, or NULL
static void *FindPluginInterface(IN const PLUGININTERFACES &provided, IN DWORD dwVersion)
{
	const LONG nInterfaces = provided.nInterfaces;
	for (LONG i = 0; i < nInterfaces; i++)
	{
		if (provided.interfaces[i].dwVersion == dwVersion)
			return provided.interfaces[i].lpInterface;
	}
	return NULL;
}

static BOOL WINAPI Server2ProvideInterface(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwVersion, IN void *lpInterface)
{
	const PLUGINSERVER2ENTRY *lpEntry = FindServer2(lpServer);
	if (!lpEntry || !lpInterface)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	// The servers are in the order of the plugins
	const DWORD iPlugin = (DWORD)(lpEntry - PluginServers2);
	PLUGININTERFACES &provided = pluginInterfaces[iPlugin];
	DWORD dwError = ERROR_SUCCESS;

	EnterCriticalSection(&g_csDataLock);

	if (FindPluginInterface(provided, dwVersion))
		dwError = ERROR_ALREADY_EXISTS;
	else if (provided.nInterfaces >= MAX_PLUGIN_INTERFACES)
		dwError = ERROR_NOT_ENOUGH_MEMORY;
	else
	{
		PLUGININTERFACE &added = provided.interfaces[provided.nInterfaces];
		added.dwVersion = dwVersion;
		added.lpInterface = lpInterface;
		// Only now can it be found
		InterlockedIncrement(&provided.nInterfaces);
	}

	LeaveCriticalSection(&g_csDataLock);

	QDebugWriteEntry("Server2ProvideInterface : Plugin slot %lu, version %lu, interface %p, error %lu", iPlugin, dwVersion, lpInterface, dwError);

	SetLastError(dwError);
	return dwError == ERROR_SUCCESS;
}

static void *WINAPI Server2GetPluginInterface(IN const MPQDRAFTSERVER2 *lpServer, IN LPCSTR lpszPluginID, IN DWORD dwVersion)
{
	if (!FindServer2(lpServer) || !lpszPluginID)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return NULL;
	}

	// Old-style plugins have no ID here, and no server to provide anything with
	for (size_t iPlugin = 0; iPlugin < pluginTexts.size() && iPlugin < MAX_MPQDRAFT_PLUGINS; iPlugin++)
	{
		if (pluginTexts[iPlugin].id.empty() || pluginTexts[iPlugin].id != lpszPluginID)
			continue;

		void *lpInterface = FindPluginInterface(pluginInterfaces[iPlugin], dwVersion);
		if (!lpInterface)
			SetLastError(ERROR_NOT_FOUND);
		return lpInterface;
	}

	SetLastError(ERROR_MOD_NOT_FOUND);
	return NULL;
}

// Adds a line to the file that collects the reports, written in one go at the end of the file, so lines from several threads don't mix, and one written just before a crash is kept. Does nothing if nothing collects the reports.
static void WriteLineTo(IN LPCSTR lpszFile, IN const std::string &line)
{
	if (!lpszFile[0])
		return;

	HANDLE hFile = CreateFileA(lpszFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (hFile != INVALID_HANDLE_VALUE)
	{
		DWORD nWritten = 0;
		WriteFile(hFile, line.data(), (DWORD)line.size(), &nWritten, NULL);
		CloseHandle(hFile);
	}
}

static void WriteReportTo(IN LPCSTR lpszFile, IN const GameReport &report)
{
	WriteLineTo(lpszFile, formatGameReport(report));
}

static void WriteGameReport(IN const GameReport &report)
{
	WriteReportTo(szReportFile, report);
}

/*
	Telling why the patch failed. When the patch fails, whoever started the game, which is MPQDraft, its command line or a SEMPQ, has to tell the user why, and for most failures only we know. So we report an error for each, to the file that collects the plugins' reports, under no plugin's name, and it's shown with theirs once the game has ended. The text is English, as we have no translations here.

	This goes for failures in the game too, which used to be shown in a window there, with the starter left to guess that something had gone wrong from how soon the game ended. If nothing collects the reports, they still are.

	We also note in the file when the game has been patched, and when a plugin has stopped it; see judgeGameReports. With that, MPQDraftPatchWait can tell a patched game that ended at once from one that was never patched.
*/

// Windows' text for an error code, in the system code page, or an empty string if it has none
static std::string SystemMessage(IN DWORD dwError)
{
	char szMessage[512] = "";
	FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, dwError, 0, szMessage, sizeof(szMessage), NULL);
	return szMessage;
}

// Reports an error of our own, in the system code page, to the file that collects the reports, if there is one
static void ReportOwnError(IN LPCSTR lpszFile, IN const std::string &message)
{
	const DWORD dwError = GetLastError();

	GameReport report;
	report.severity = MPQDRAFT_REPORT_ERROR;
	report.message = ansiToUtf8(message);
	WriteReportTo(lpszFile, report);
	QDebugWriteEntry("ReportOwnError : \"%s\"", message.c_str());

	SetLastError(dwError);
}

// An error in the game that it can't go on after. The caller ends the game.
static void FatalGameError(IN const std::string &message)
{
	if (szReportFile[0])
		ReportOwnError(szReportFile, message);
	else
		MessageBox(NULL, gameErrorWindowText(message).c_str(), "MPQDraft Error", MB_OK | MB_ICONSTOP);
}

static void WriteGameNote(IN const char *lpszNote)
{
	WriteLineTo(szReportFile, formatGameNote(lpszNote));
}

static void WINAPI Server2Report(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwSeverity, IN LPCSTR lpszMessage)
{
	const PLUGINSERVER2ENTRY *lpEntry = FindServer2(lpServer);
	if (!lpEntry || !lpszMessage || !szReportFile[0])
		return;

	GameReport report;
	report.severity = dwSeverity;
	// The servers are in the order of the plugins
	const size_t iPlugin = lpEntry - PluginServers2;
	if (iPlugin < pluginTexts.size())
		report.plugin = pluginTexts[iPlugin].name;
	report.message = lpszMessage;

	const DWORD dwError = GetLastError();
	WriteGameReport(report);
	QDebugWriteEntry("Server2Report : Severity %lu, \"%s\"", dwSeverity, lpszMessage);
	SetLastError(dwError);
}

/*
	Crashes outside the calls we make into plugins. A crash nothing in the game handles reaches the filter Windows calls last, which we set in the game before any of its code runs. We report it like a plugin's crash in a call of ours: under the plugin whose DLL it happened in, if it's one, such as in a plugin's own thread or hook, or else as the game's. The details go to a crash log of their own in the temporary folder, which the report names.

	The filter that was set before ours, if any, is asked first, and can still handle the crash. Otherwise, if something collects the reports, we end the game with the exception as its exit code, as Windows does for a crash, as the report is shown once the game has ended, and a crash window from Windows as well would say the same twice. Under Wine, that window is a debugger that holds the game open. If nothing collects the reports, the crash goes on to Windows, so the user is told of it. A debugger that's attached sees the crash before any of this. A game that sets a filter of its own replaces ours, which leaves crashes to the game, as without MPQDraft.

	Only the game gets the filter, not a launcher or another program it starts, as their crashes aren't the game's.
*/

// The name a plugin is reported under: its own, or for old-style plugins, which have none here, its file's
static std::string PluginReportName(IN DWORD iPlugin)
{
	std::string name;
	if (iPlugin < pluginTexts.size())
		name = pluginTexts[iPlugin].name;

	char szFile[MPQDRAFT_MAX_PATH];
	if (name.empty() && iPlugin < MAX_MPQDRAFT_PLUGINS && hPluginModules[iPlugin]
		&& GetModuleFileNameA(hPluginModules[iPlugin], szFile, sizeof(szFile)))
		name = ansiToUtf8(BaseName(szFile));
	return name;
}

// Writes the crash log, and returns the report's text: the start given, then the exception, where it happened, as a place in a file if it's in one, as a plugin's author can look that up, and where the log is
static std::string ReportCrashDetails(IN const std::string &start, IN EXCEPTION_RECORD *lpRecord, IN CONTEXT *lpContext)
{
	char szException[32];
	wsprintfA(szException, " (exception 0x%08X at ", lpRecord->ExceptionCode);
	const std::string message = start + szException + crashDescribeAddress(lpRecord->ExceptionAddress) + ")";

	const std::string logPath = crashWriteLog(crashFormatLog(*lpRecord, *lpContext, message));
	QDebugWriteEntry("ReportCrashDetails : \"%s\", log \"%s\"", message.c_str(), logPath.c_str());
	return logPath.empty() ? message + "." : message + ". The details are in " + logPath + ".";
}

// Reports that a plugin crashed in a call from us, as an error in its name, with the details in a crash log. See CPluginCall.
static void ReportPluginCrash(IN DWORD iPlugin, IN LPCSTR lpszCall, IN EXCEPTION_RECORD *lpRecord, IN CONTEXT *lpContext)
{
	GameReport report;
	report.severity = MPQDRAFT_REPORT_ERROR;
	report.plugin = PluginReportName(iPlugin);
	report.message = ansiToUtf8(ReportCrashDetails(std::string("Crashed in ") + lpszCall, lpRecord, lpContext));
	WriteGameReport(report);
}

// The plugin whose DLL an address is in, or MAX_MPQDRAFT_PLUGINS if none
static DWORD PluginAt(IN const void *lpAddress)
{
	HMODULE hModule = NULL;
	if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)lpAddress, &hModule))
		return MAX_MPQDRAFT_PLUGINS;

	for (DWORD iPlugin = 0; iPlugin < MAX_MPQDRAFT_PLUGINS; iPlugin++)
	{
		if (hPluginModules[iPlugin] && hPluginModules[iPlugin] == hModule)
			return iPlugin;
	}
	return MAX_MPQDRAFT_PLUGINS;
}

static LONG WINAPI GameCrashFilter(IN EXCEPTION_POINTERS *lpPointers)
{
	// Only the first crash is reported: if reporting it crashes too, or another thread crashes meanwhile, it just goes on
	static LONG nReporting = 0;
	if (szReportFile[0] && !InterlockedExchange(&nReporting, 1))
	{
		EXCEPTION_RECORD *lpRecord = lpPointers->ExceptionRecord;
		const DWORD iPlugin = PluginAt(lpRecord->ExceptionAddress);

		GameReport report;
		report.severity = MPQDRAFT_REPORT_ERROR;
		if (iPlugin < MAX_MPQDRAFT_PLUGINS)
			report.plugin = PluginReportName(iPlugin);
		report.message = ansiToUtf8(ReportCrashDetails(iPlugin < MAX_MPQDRAFT_PLUGINS ? "Crashed" : "The game crashed", lpRecord, lpPointers->ContextRecord));
		WriteGameReport(report);
	}

	const LONG nPrevious = pfnPreviousCrashFilter ? pfnPreviousCrashFilter(lpPointers) : EXCEPTION_CONTINUE_SEARCH;
	if (nPrevious == EXCEPTION_CONTINUE_EXECUTION || !szReportFile[0])
		return nPrevious;

	TerminateProcess(GetCurrentProcess(), lpPointers->ExceptionRecord->ExceptionCode);
	return EXCEPTION_EXECUTE_HANDLER;
}

// The values of each new-style plugin's settings, by its place in the list of plugins. Set up by LoadPlugins, then constant. The strings mustn't move once pointed to.
// Never freed, as pluginTexts, since plugins are given pointers to them.
struct PLUGINSETTINGS
{
	std::vector<std::pair<std::string, std::string> > values;
	std::vector<MPQDRAFTSETTING2> settings;
};
static PLUGINSETTINGS *const PluginSettings2 = new PLUGINSETTINGS[MAX_MPQDRAFT_PLUGINS];

// Reads a whole file, or returns an empty string
static std::string ReadWholeFile(IN LPCSTR lpszPath)
{
	std::string text;
	HANDLE hFile = CreateFileA(lpszPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE)
		return text;

	char buffer[4096];
	DWORD nRead = 0;
	while (ReadFile(hFile, buffer, sizeof(buffer), &nRead, NULL) && nRead)
		text.append(buffer, nRead);
	CloseHandle(hFile);
	return text;
}

// Finds the values of a plugin's settings from the modules MPQDraft gave it, as PluginSettings.h describes. Settings without one get their defaults.
static void FindPluginSettings(IN CPluginServer &server, IN DWORD dwComponentID, IN const std::vector<PluginSetting> &declared, OUT PLUGINSETTINGS &found)
{
	char szFileName[MPQDRAFT_MAX_PATH] = "";
	std::map<std::string, std::string> given;
	if (server.GetPluginModule(dwComponentID, SETTINGS_VALUES_MODULE_ID, szFileName))
		given = ParseSettingValues(ReadWholeFile(szFileName));

	for (size_t i = 0; i < declared.size(); i++)
	{
		std::string value = declared[i].defaultValue;
		if (declared[i].type == PluginSetting::File)
		{
			value.clear();
			if (server.GetPluginModule(dwComponentID, settingFileModuleID((uint32_t)i), szFileName))
				value = ansiToUtf8(szFileName);
		}
		else if (given.count(declared[i].name))
			value = given[declared[i].name];
		found.values.push_back(std::make_pair(declared[i].name, value));
	}

	for (size_t i = 0; i < found.values.size(); i++)
	{
		MPQDRAFTSETTING2 setting = { found.values[i].first.c_str(), found.values[i].second.c_str() };
		found.settings.push_back(setting);
	}
}

// Whether a debugger is attached to this process
static bool IsBeingDebugged()
{
	BOOL bRemote = FALSE;
	return IsDebuggerPresent() || (CheckRemoteDebuggerPresent(GetCurrentProcess(), &bRemote) && bRemote);
}

// For plugin authors, with MPQD_WAIT_FOR_DEBUGGER: waits for a debugger to attach to this process, for as long as it takes, and then stops in it, on the thread that's about to load the plugins. From there the author can set breakpoints in a plugin before any of it has run.
static void WaitForDebugger()
{
	QDebugWriteEntry("WaitForDebugger : Waiting for a debugger to attach to process %lu", GetCurrentProcessId());
	while (!IsBeingDebugged())
		Sleep(100);

	QDebugWriteEntry("WaitForDebugger : A debugger has attached");
	// Our own breakpoint rather than DebugBreak's, so that the debugger stops here and not inside Windows
#ifdef _MSC_VER
	__debugbreak();
#else
	__asm__ __volatile__("int3");
#endif
}

// Loads and initializes the plugins. lpbStoppedByPlugin is set if a new-style plugin's InitializePlugin failed, which means the plugin wants the game stopped, and has told the user why.
BOOL LoadPlugins(OUT BOOL *lpbStoppedByPlugin)
{
	*lpbStoppedByPlugin = FALSE;

	QDebugWriteEntry("LoadPlugins()");

	// New-style plugins are told the language MPQDraft was shown in, or else Windows'
	char szLanguage[sizeof(lpPatchContext->szLanguage)];
	memcpy(szLanguage, lpPatchContext->szLanguage, sizeof(szLanguage));
	szLanguage[sizeof(szLanguage) - 1] = '\0';
	if (!SetPluginLanguage(szLanguage))
		SetPluginLanguage(NULL);

	// Plugins are treated exactly the same as any other auxilliary module, save that they're marked for execute. Only load modules having that flag
	MPQDRAFTPLUGINMODULE *lpModules = (MPQDRAFTPLUGINMODULE *)((LPBYTE)lpPatchContext + lpPatchContext->dwModulesOffset);
	DescribeGame(lpModules, lpPatchContext->nModules);

	// A plugin's author may want a debugger in place before any plugin is loaded
	if ((lpPatchContext->dwFlags & MPQD_WAIT_FOR_DEBUGGER) && !pluginTexts.empty())
		WaitForDebugger();

	for (DWORD iCurAuxModule = 0; iCurAuxModule < lpPatchContext->nModules; iCurAuxModule++)
	{
		QDebugWriteEntry("LoadPlugins : Module slot %lu, execute %d", iCurAuxModule, lpModules[iCurAuxModule].bExecute);

		if (lpModules[iCurAuxModule].bExecute)
		{
			// First of all, load the DLL containing the plugin. The DLLs it imports are looked for beside it first, as it may ship some of its own.
			HMODULE hDLLModule = LoadLibraryExA(lpModules[iCurAuxModule].szModuleFileName, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
			QDebugWriteEntry("LoadPlugins : LoadLibrary returned %p on \"%s\"", hDLLModule, lpModules[iCurAuxModule].szModuleFileName);

			if (!hDLLModule)
			{
				const DWORD dwError = GetLastError();
				pluginLoadError = describePluginLoadError(BaseName(lpModules[iCurAuxModule].szModuleFileName), "loaded", dwError, SystemMessage(dwError));
				return FALSE;
			}

			// Next, patch the modules to make sure that calls to Storm functions by plugins behave as expected based on the patch MPQs. Remember that we only patched modules imported by the host executable earlier, so we need to patch the modules manually.
			BOOL bRetVal = PatchModuleFunctions(hDLLModule);
			QDebugWriteEntry("LoadPlugins : PatchModuleFunctions returned %d", bRetVal);

			// Get the plugin, of either style. It's never freed, as plugins are never unloaded.
			PLUGINSERVER2ENTRY *lpServer2 = &PluginServers2[nNumPlugins];
			lpServer2->server.cbSize = sizeof(MPQDRAFTSERVER2);
			lpServer2->server.GetPluginModule = Server2GetPluginModule;
			lpServer2->server.GetOpenMPQs = Server2GetOpenMPQs;
			lpServer2->server.ReadMPQFile = Server2ReadMPQFile;
			lpServer2->server.Report = Server2Report;
			lpServer2->server.HookFunction = Server2HookFunction;
			lpServer2->server.ProvideInterface = Server2ProvideInterface;
			lpServer2->server.GetPluginInterface = Server2GetPluginInterface;
			lpServer2->server.lpszGame = gameName.c_str();
			lpServer2->server.lpszTargetPath = targetPath.c_str();
			lpServer2->server.lpszGameVersion = gameVersion.c_str();
			lpServer2->server.nProcessDepth = nProcessDepth;
			lpServer2->server.nEarlierGameProcesses = nEarlierTargets;
			lpServer2->server.lpszParentPath = parentPath.c_str();
			lpServer2->server.nPlugins = (DWORD)pluginInfos.size();
			lpServer2->server.cbPluginInfo = sizeof(MPQDRAFTPLUGININFO2);
			lpServer2->server.lpPlugins = pluginInfos.empty() ? NULL : &pluginInfos[0];
			PLUGINSETTINGS &settings = PluginSettings2[nNumPlugins];
			FindPluginSettings(PluginServer, lpModules[iCurAuxModule].dwComponentID, pluginTexts[nNumPlugins].settings, settings);
			lpServer2->server.nSettings = (DWORD)settings.settings.size();
			lpServer2->server.cbSetting = sizeof(MPQDRAFTSETTING2);
			lpServer2->server.lpSettings = settings.settings.empty() ? NULL : &settings.settings[0];
			lpServer2->dwComponentID = lpModules[iCurAuxModule].dwComponentID;
			// Set already, so that a plugin that crashes from here on can be named by its file
			hPluginModules[nNumPlugins] = hDLLModule;
			CPlugin *pPlugin = NULL;
			{
				CPluginCall call(nNumPlugins, HasNewStyleEntryPoint(hDLLModule) ? "GetMPQDraftPlugin2" : "GetMPQDraftPlugin");
				pPlugin = LoadPlugin(hDLLModule, MPQDRAFT_HOST_GAME, &PluginServer, &lpServer2->server);
			}
			QDebugWriteEntry("LoadPlugins : LoadPlugin returned %p, new style %d", pPlugin, pPlugin && pPlugin->IsNewStyle());

			if (!pPlugin)
			{
				pluginLoadError = describePluginLoadError(BaseName(lpModules[iCurAuxModule].szModuleFileName),
					"used: it isn't an MPQDraft plugin, or it's for a newer MPQDraft", 0, "");
				// Not unloaded, as with any plugin, as it may have hooked functions already
				hPluginModules[nNumPlugins] = NULL;
				return FALSE;
			}

			// Finally, initialize the plugin to allow it to do any patching of the host it needs to, then add it to our list of plugins
			{
				CPluginCall call(nNumPlugins, "InitializePlugin");
				bRetVal = pPlugin->Initialize();
			}
			QDebugWriteEntry("LoadPlugins : InitializePlugin returned %d", bRetVal);

			if (!bRetVal)
			{
				// A new-style plugin has told the user why itself. An old-style one has no way to.
				*lpbStoppedByPlugin = pPlugin->IsNewStyle();
				pluginLoadError = describePluginLoadError(BaseName(lpModules[iCurAuxModule].szModuleFileName), "started", 0, "");
				delete pPlugin;
				// Not unloaded, as with any plugin: the hooks it made stay in every import table, and a DLL
				// that calls a hooked function as the game exits would jump into memory that's gone
				hPluginModules[nNumPlugins] = NULL;
				return FALSE;
			}

			pPlugins[nNumPlugins] = pPlugin;

			nNumPlugins++;
		}
	}

	return TRUE;
}

// What a plugin is given while it prepares the game, in the process that starts it. Only one at a time.
struct LAUNCHENTRY
{
	MPQDRAFTLAUNCH2 launch;
	CPluginServer *lpServer;
	DWORD dwComponentID;
	std::string pluginName;
	LPCSTR lpszReportFile;
	bool bErrorReported;
};
static LAUNCHENTRY *lpCurrentLaunch = NULL;

static BOOL WINAPI LaunchGetPluginModule(IN const MPQDRAFTLAUNCH2 *lpLaunch, IN DWORD dwModuleID, OUT LPSTR lpszFileName, IN DWORD nBufferSize)
{
	LAUNCHENTRY *lpEntry = lpCurrentLaunch;
	char szFileName[MPQDRAFT_MAX_PATH] = "";
	if (!lpEntry || lpLaunch != &lpEntry->launch || !lpszFileName || !lpEntry->lpServer->GetPluginModule(lpEntry->dwComponentID, dwModuleID, szFileName))
		return FALSE;

	const std::string fileName = ansiToUtf8(szFileName);
	if (fileName.length() >= nBufferSize)
		return FALSE;

	memcpy(lpszFileName, fileName.c_str(), fileName.length() + 1);
	return TRUE;
}

static void WINAPI LaunchReport(IN const MPQDRAFTLAUNCH2 *lpLaunch, IN DWORD dwSeverity, IN LPCSTR lpszMessage)
{
	LAUNCHENTRY *lpEntry = lpCurrentLaunch;
	if (!lpEntry || lpLaunch != &lpEntry->launch || !lpszMessage)
		return;

	// As in the game, a severity that isn't known counts as an error
	if (dwSeverity != MPQDRAFT_REPORT_WARNING && dwSeverity != MPQDRAFT_REPORT_INFO)
		lpEntry->bErrorReported = true;

	GameReport report;
	report.severity = dwSeverity;
	report.plugin = lpEntry->pluginName;
	report.message = lpszMessage;
	WriteReportTo(lpEntry->lpszReportFile, report);
	QDebugWriteEntry("LaunchReport : Severity %lu, \"%s\"", dwSeverity, lpszMessage);
}

// A new-style plugin loaded in the process that's about to start the game
struct LAUNCHPLUGIN
{
	HMODULE hDLLModule;
	CPlugin *pPlugin;	// NULL if the DLL isn't a usable plugin
	DWORD iModule;		// Its place among the modules
	size_t iText;		// Its place among the plugins' descriptions
};

// Writes an error for a plugin to the file whoever started this collects the reports in
static void ReportLaunchError(IN LPCSTR lpszReportFile, IN const std::string &pluginName, IN const std::string &message)
{
	GameReport report;
	report.severity = MPQDRAFT_REPORT_ERROR;
	report.plugin = pluginName;
	report.message = message;
	WriteReportTo(lpszReportFile, report);
	QDebugWriteEntry("ReportLaunchError : \"%s\"", message.c_str());
}

// Why a plugin can't be used with the game's program, when the plugin doesn't say
static std::string DescribeRefusedProgram(IN const std::string &target, IN const std::string &version)
{
	const size_t slash = target.find_last_of("\\/");
	std::string text = "Can't be used with this copy of the game (" + (slash == std::string::npos ? target : target.substr(slash + 1));
	if (!version.empty())
		text += ", version " + version;
	return text + ")";
}

// Has each new-style plugin check the game's program and prepare for the game, in this process, which is the one about to start it. Returns FALSE if one of them stops the game from starting. Old-style plugins aren't loaded, and a plugin that can't be loaded here is left for the game to refuse.
static BOOL PrepareGame(IN const MPQDRAFTPATCHCONTEXT *lpContext, IN LPCSTR lpszTargetPath, IN DWORD nPatchMPQs, IN OPTIONAL const LPCSTR *lplpszMPQNames)
{
	if (!lpContext->nModules)
		return TRUE;

	MPQDRAFTPLUGINMODULE *lpModules = (MPQDRAFTPLUGINMODULE *)((LPBYTE)lpContext + lpContext->dwModulesOffset);
	// Only used if the caller hasn't given a host of its own
	char szLanguage[sizeof(lpContext->szLanguage)];
	memcpy(szLanguage, lpContext->szLanguage, sizeof(szLanguage));
	szLanguage[sizeof(szLanguage) - 1] = '\0';
	if (!SetPluginLanguage(szLanguage))
		SetPluginLanguage(NULL);

	std::vector<PLUGINTEXT> texts;
	DescribePlugins(lpModules, lpContext->nModules, MPQDRAFT_HOST_SETUP, texts);

	bool bAnyNewStyle = false;
	for (size_t i = 0; i < texts.size(); i++)
		bAnyNewStyle = bAnyNewStyle || !texts[i].id.empty();
	if (!bAnyNewStyle)
		return TRUE;

	const std::string game = gameForProgram(lpszTargetPath), target = ansiToUtf8(lpszTargetPath), version = getProgramVersion(lpszTargetPath);
	std::vector<std::string> mpqs;
	for (DWORD i = 0; i < nPatchMPQs; i++)
		mpqs.push_back(ansiToUtf8(lplpszMPQNames[i]));
	std::vector<LPCSTR> mpqPointers;
	for (size_t i = 0; i < mpqs.size(); i++)
		mpqPointers.push_back(mpqs[i].c_str());
	std::vector<MPQDRAFTPLUGININFO2> infos;
	for (size_t i = 0; i < texts.size(); i++)
	{
		MPQDRAFTPLUGININFO2 info = { texts[i].id.c_str(), texts[i].name.c_str(), texts[i].version.c_str() };
		infos.push_back(info);
	}

	CPluginServer server;
	server.SetModules(lpModules, lpContext->nModules);

	// Every new-style plugin is loaded first, as all of them are asked about the program before any prepares
	std::vector<LAUNCHPLUGIN> plugins;
	size_t iPlugin = 0;
	for (DWORD iModule = 0; iModule < lpContext->nModules; iModule++)
	{
		if (!lpModules[iModule].bExecute)
			continue;
		const size_t iText = iPlugin++;
		if (texts[iText].id.empty())
			continue;

		LAUNCHPLUGIN plugin = { NULL, NULL, iModule, iText };
		plugin.hDLLModule = LoadLibraryExA(lpModules[iModule].szModuleFileName, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
		QDebugWriteEntry("PrepareGame : LoadLibrary returned %p on \"%s\"", plugin.hDLLModule, lpModules[iModule].szModuleFileName);
		if (!plugin.hDLLModule)
			continue;

		plugin.pPlugin = LoadPlugin(plugin.hDLLModule, MPQDRAFT_HOST_SETUP, NULL, NULL);
		plugins.push_back(plugin);
	}

	// Whether each plugin can be used with the program that's here. MPQDraft's wizards and command line have asked already, but a SEMPQ's player may have another version of the game than whoever made it had.
	BOOL bRetVal = TRUE;
	for (size_t i = 0; i < plugins.size(); i++)
	{
		CPlugin *pPlugin = plugins[i].pPlugin;
		if (!pPlugin || pPlugin->CanPatchExecutable(lpszTargetPath))
			continue;

		const std::string reason = pPlugin->GetErrorMessage();
		QDebugWriteEntry("PrepareGame : CanPatchExecutable refused \"%s\"", lpszTargetPath);
		ReportLaunchError(lpContext->szReportFile, texts[plugins[i].iText].name, reason.empty() ? DescribeRefusedProgram(target, version) : reason);
		bRetVal = FALSE;
	}

	for (size_t i = 0; bRetVal && i < plugins.size(); i++)
	{
		CPlugin *pPlugin = plugins[i].pPlugin;
		if (!pPlugin || !pPlugin->HasPrepareGame())
			continue;

		const DWORD iModule = plugins[i].iModule;
		const PLUGINTEXT &text = texts[plugins[i].iText];
		PLUGINSETTINGS settings;
		FindPluginSettings(server, lpModules[iModule].dwComponentID, text.settings, settings);

		LAUNCHENTRY entry;
		memset(&entry.launch, 0, sizeof(entry.launch));
		entry.launch.cbSize = sizeof(MPQDRAFTLAUNCH2);
		entry.launch.lpszGame = game.c_str();
		entry.launch.lpszTargetPath = target.c_str();
		entry.launch.lpszGameVersion = version.c_str();
		entry.launch.nMPQs = (DWORD)mpqPointers.size();
		entry.launch.lplpszMPQs = mpqPointers.empty() ? NULL : &mpqPointers[0];
		entry.launch.nPlugins = (DWORD)infos.size();
		entry.launch.cbPluginInfo = sizeof(MPQDRAFTPLUGININFO2);
		entry.launch.lpPlugins = &infos[0];
		entry.launch.nSettings = (DWORD)settings.settings.size();
		entry.launch.cbSetting = sizeof(MPQDRAFTSETTING2);
		entry.launch.lpSettings = settings.settings.empty() ? NULL : &settings.settings[0];
		entry.launch.GetPluginModule = LaunchGetPluginModule;
		entry.launch.Report = LaunchReport;
		entry.lpServer = &server;
		entry.dwComponentID = lpModules[iModule].dwComponentID;
		entry.pluginName = text.name;
		entry.lpszReportFile = lpContext->szReportFile;
		entry.bErrorReported = false;

		lpCurrentLaunch = &entry;
		bRetVal = pPlugin->PrepareGame(&entry.launch);
		lpCurrentLaunch = NULL;
		QDebugWriteEntry("PrepareGame : PrepareGame returned %d", bRetVal);

		// Whoever started this shows the errors, so there has to be one
		if (!bRetVal && !entry.bErrorReported)
			ReportLaunchError(lpContext->szReportFile, text.name, "Stopped the game from starting, without saying why");
	}

	// The last loaded first
	for (size_t i = plugins.size(); i > 0; i--)
	{
		delete plugins[i - 1].pPlugin;
		FreeLibrary(plugins[i - 1].hDLLModule);
	}

	return bRetVal;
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

// Unload the patch MPQs previously loaded
BOOL UnloadPatchMPQs()
{
	QDebugWriteEntry("UnloadPatchMPQs()");

	// Unload the MPQs in the reverse of the order they were loaded in
	for (DWORD dwCurMPQ = nOpenPatchMPQs; dwCurMPQ-- > 0; )
	{
		assert(hOpenPatchMPQs[dwCurMPQ]);

		QDebugWriteEntry("UnloadPatchMPQs : Unloading MPQ slot %lu, HANDLE %p", dwCurMPQ, hOpenPatchMPQs[dwCurMPQ]);

		const OPENMPQ mpq = DescribePatchMPQ(dwCurMPQ);
		SFileCloseArchive(hOpenPatchMPQs[dwCurMPQ]);
		NoteMPQChange(MPQDRAFT_MPQ_CLOSED, mpq, dwCurMPQ);
		hOpenPatchMPQs[dwCurMPQ] = NULL;
	}

	nOpenPatchMPQs = 0;

	bMPQsLoaded = FALSE;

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

// A game MPQDraftPatchStart has started, for MPQDraftPatchWait: when, what, the process of the program that was started, to ask what it exited with, and how to tell that the game has ended
struct MPQDRAFTPATCHSESSION
{
	DWORD dwStartTick;
	std::string program, target;
	DWORD nShuntCount;
	HANDLE hProcess;
	std::string reportFile;
	char szRunningName[sizeof(((MPQDRAFTPATCHCONTEXT *)NULL)->szRunningName)];
};

// The folder of the program that asks for the patch, as the patch context logs it
static std::string CallerFolder()
{
	char szPath[MAX_PATH + 1] = "";
	if (!GetModuleFileNameA(NULL, szPath, MAX_PATH))
		return std::string();
	szPath[MAX_PATH] = '\0';
	return parentDirectory(szPath);
}

// Exported. Everything up to the game running, patched; see MPQDraftPatchStartPtr. The plugins that prepare the game are called here, on the caller's thread. MPQDraft's wizard calls this and then MPQDraftPatchWait on a thread of its own, so its windows aren't stuck while the game runs.
extern "C" MPQDRAFTPATCHSESSION *WINAPI MPQDraftPatchStart(IN const MPQDRAFTPATCHREQUEST *lpRequest)
{
	// Every pointer has to be there before anything reads them. Release builds have no asserts, so this is checked for real.
	const char* lpszLimitError = checkPatchRequest(lpRequest);
	// Nothing can be reported without a usable request, and the error code says why
	if (lpszLimitError && (!lpRequest || lpRequest->cbSize != sizeof(MPQDRAFTPATCHREQUEST)))
	{
		QDebugWriteEntry("MPQDraftPatchStart : %s", lpszLimitError);
		SetLastError(ERROR_INVALID_PARAMETER);
		return NULL;
	}

	const MPQDRAFTPATCHREQUEST &request = *lpRequest;
	// Why it couldn't be started is reported for whoever asked to show, as an error of our own; see "Telling why the patch failed"
	LPCSTR lpszReportFile = lpszLimitError || !request.lpszReportFile ? "" : request.lpszReportFile;
	const LPCSTR lpszTargetPath = request.lpszTargetPath ? request.lpszTargetPath : request.lpszProgramPath;
	if (!lpszLimitError && request.lpszLanguage && request.lpszLanguage[0] && !IsLanguageTag(request.lpszLanguage))
		lpszLimitError = "The language given isn't a language tag.";
	// The arrays in the game process have a fixed size, so don't let a patch that overflows them get that far
	if (!lpszLimitError)
		lpszLimitError = checkPatchLimits(request.nMPQs, request.nModules, request.lpModules);
	if (!lpszLimitError)
		lpszLimitError = checkPatchPaths(request.lpszProgramPath, request.nMPQs, request.lplpszMPQs);
	if (!lpszLimitError)
		lpszLimitError = checkPatchPaths(lpszTargetPath, 0, NULL);
	// Nor one that would patch nothing, without saying so
	if (!lpszLimitError)
		lpszLimitError = checkPatchFlags(request.dwFlags, request.nShuntCount);
	if (lpszLimitError)
	{
		QDebugWriteEntry("MPQDraftPatchStart : %s", lpszLimitError);
		ReportOwnError(lpszReportFile, lpszLimitError);
		SetLastError(ERROR_INVALID_PARAMETER);
		return NULL;
	}

	// Create a new context from the request, which has been checked above
	MPQDRAFTPATCHCONTEXT *pPatchContext;
	HANDLE hPatchContext;

	HANDLE hGameRunning = NULL;
	const std::string mpqDraftDir = CallerFolder();
	if (!CreatePatchContext(request.dwFlags, mpqDraftDir.c_str(), lpszTargetPath, request.nShuntCount, request.nMPQs, request.nModules,
		const_cast<LPCSTR *>(request.lplpszMPQs), request.lpModules, request.lpszLanguage, lpszReportFile, hPatchContext, &pPatchContext, hGameRunning))
	{
		const DWORD dwError = GetLastError();
		ReportOwnError(lpszReportFile, "MPQDraft could not set up the patch.\n\n" + describeSystemError(dwError, SystemMessage(dwError)));
		SetLastError(dwError);
		return NULL;
	}

	// The plugins get to prepare before the game's process exists, and may stop it from starting. Those the caller has loaded keep the host they got then.
	SetSetupHost(request.lpHost);
	const BOOL bPrepared = PrepareGame(pPatchContext, lpszTargetPath, request.nMPQs, request.lplpszMPQs);
	SetSetupHost(NULL);
	if (!bPrepared)
	{
		CloseContext(hPatchContext, pPatchContext);
		CloseHandle(hGameRunning);
		SetLastError(ERROR_CANCELLED);
		return NULL;
	}

	MPQDRAFTPATCHSESSION *lpSession = new MPQDRAFTPATCHSESSION;
	lpSession->program = request.lpszProgramPath;
	lpSession->target = lpszTargetPath;
	lpSession->nShuntCount = request.nShuntCount;
	lpSession->hProcess = NULL;
	lpSession->reportFile = lpszReportFile;
	memcpy(lpSession->szRunningName, pPatchContext->szRunningName, sizeof(lpSession->szRunningName));
	lpSession->szRunningName[sizeof(lpSession->szRunningName) - 1] = '\0';

	// Now we have a context. Everything else that's part of the patching process will be done by CreateAndPatchProcess.
	PROCESS_INFORMATION processInfo;
	memset(&processInfo, 0, sizeof(processInfo));
	STARTUPINFOA si;
	GetStartupInfoA(&si);
	std::string commandLine = buildCommandLine(request.lpszProgramPath, request.lpszParameters ? request.lpszParameters : "");
	const std::string startFolder = request.lpszStartFolder ? request.lpszStartFolder : parentDirectory(request.lpszProgramPath);

	lpSession->dwStartTick = GetTickCount();
	DWORD dwFailedAt = 0;

	BOOL bRetVal = CreateAndPatchProcess(request.lpszProgramPath, &commandLine[0], NULL, NULL, FALSE, 0, NULL, startFolder.c_str(), &si, &processInfo,
		hPatchContext, hGameRunning, request.nShuntCount, 0, 0, "", (LPPATCHERENTRYPOINT)MPQDraftInitialize, &dwFailedAt);
	const DWORD dwError = bRetVal ? ERROR_SUCCESS : GetLastError();

	// We're going to close the handles here because if injecting it into the process succeeded, that process will now have a reference to the context, so it will stay put. If injection failed, we need to close the context anyway, as part of clean-up.
	CloseContext(hPatchContext, pPatchContext);
	CloseHandle(hGameRunning);

	if (!bRetVal)
	{
		// CreateAndPatchProcess has closed the process, and its handles
		const std::string &program = lpSession->program;
		ReportOwnError(lpszReportFile, dwFailedAt == PATCH_FAILED_AT_START ? describeStartError(program, dwError, SystemMessage(dwError))
			: dwFailedAt == PATCH_FAILED_64_BIT ? describe64BitProgram(program)
			: describeInjectionError(program, dwError, SystemMessage(dwError)));
		delete lpSession;
		SetLastError(dwError);
		return NULL;
	}

	// The game is running now, and MPQDraftPatchWait waits for it to finish
	CloseHandle(processInfo.hThread);
	lpSession->hProcess = processInfo.hProcess;
	return lpSession;
}

// Exported. After MPQDraftPatchStart: waits for the game to end, and frees the session. It calls no plugin, and can be on another thread than the game was started on.
extern "C" BOOL WINAPI MPQDraftPatchWait(IN MPQDRAFTPATCHSESSION *lpSession)
{
	if (!lpSession)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	// Freed on the way out, whatever the result
	std::unique_ptr<MPQDRAFTPATCHSESSION> session(lpSession);

	WaitForContextClose(session->szRunningName);

	// What the program we started exited with, which may say something if it never got to be patched
	DWORD dwExitCode = 0;
	BOOL bExitCodeKnown = FALSE;
	if (session->hProcess)
	{
		bExitCodeKnown = GetExitCodeProcess(session->hProcess, &dwExitCode) && dwExitCode != STILL_ACTIVE;
		CloseHandle(session->hProcess);
		session->hProcess = NULL;
	}

	LPCSTR lpszReportFile = session->reportFile.c_str();
	if (!lpszReportFile[0])
	{
		// Nothing collects what's reported in the game, which leaves the time it ran for: a very quick exit probably indicates injection failure, rather than the program closing normally
		if (GetTickCount() - session->dwStartTick < 2000)
			return FALSE;	// Doesn't look good

		return TRUE;	// V
	}

	// The game notes in the file that it was patched, and reports what stops it; see "Telling why the patch failed"
	switch (judgeGameReports(readGameReportFile(lpszReportFile)))
	{
		case GAME_PATCHED:
			return TRUE;

		case GAME_STOPPED_BY_PLUGIN:
			// The plugin has told the user why, as when one stops the game from starting
			SetLastError(ERROR_CANCELLED);
			return FALSE;

		case GAME_FAILED:
			break;

		case GAME_NOT_PATCHED:
			// Nothing says that anything was patched, or why not. If the program we started is the one to patch, at once, then it did start, and if it also ran for a while, the likeliest reason is that it couldn't write to the file. That isn't called a failure: it's judged by how long it ran, as without a file.
			if (!session->nShuntCount && !_stricmp(session->program.c_str(), session->target.c_str()) && GetTickCount() - session->dwStartTick >= 2000)
				return TRUE;

			// Otherwise we say what we can
			ReportOwnError(lpszReportFile, describeNotPatched(session->program, session->target, session->nShuntCount, bExitCodeKnown != FALSE, dwExitCode));
			break;
	}

	SetLastError(ERROR_GEN_FAILURE);
	return FALSE;
}

// Exported. The patcher function that is the border between MPQDraft and the MPQDraftDLL, the latter performing all patching itself: starts the game, and waits for it to end
extern "C" BOOL WINAPI MPQDraftPatch(IN const MPQDRAFTPATCHREQUEST *lpRequest)
{
	MPQDRAFTPATCHSESSION *lpSession = MPQDraftPatchStart(lpRequest);
	if (!lpSession)
		return FALSE;

	return MPQDraftPatchWait(lpSession);
}
