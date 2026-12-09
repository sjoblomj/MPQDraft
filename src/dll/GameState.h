/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// GameState.h : What the parts of the patcher DLL's game side share: the state
// of the patch in this process, Storm's functions, the open MPQs, the plugins,
// and the functions one part calls in another. Only the DLL's own files include
// it.
//
// The DLL's files, by job:
//   MPQDraftDLL.cpp     Setting up in a new process, and closing down
//   StormHooks.cpp      Storm's hooks, the patch MPQs and the list of open MPQs
//   WindowsHooks.cpp    Windows' hooks: processes, windows, DLLs and exiting
//   PluginHooks.cpp     The functions plugins hook, and their chains
//   PluginHost.cpp      Loading plugins in the game, and their servers
//   GameReporting.cpp   Reports, notes and crashes, for whoever started the game
//   Launcher.cpp        The starter's side: preparing the game, starting it,
//                       and waiting for it, in the program that starts it

#ifndef GAMESTATE_H
#define GAMESTATE_H

// The patcher is only built with GCC (MinGW) for 32-bit x86. CPluginCall's
// exception frames, the caller of GetProcAddress in its hook, and the loader
// injected into the game are written for it, and with another compiler the
// patcher couldn't say which plugin crashed, nor keep a plugin's own lookups
// from its hooks.
#if !defined(__GNUC__) || !defined(__i386__)
#error "The patcher is only built with GCC (MinGW) for 32-bit x86"
#endif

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
#include "core/LaunchErrors.h"
#include "core/PluginLoader.h"
#include "core/TextEncoding.h"
#include "core/GameData.h"
#include "core/PluginDescription.h"
#include "core/PluginSettings.h"
#include "core/System.h"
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

// An MPQ open in the game, as new-style plugins are told of it
struct OPENMPQ
{
	HANDLE hMPQ;
	DWORD dwMPQID;		// Given when it's opened, and never given again, so later ones have higher IDs
	DWORD dwKind;		// MPQDRAFT_MPQ_*
	DWORD dwPriority;
	std::string fileName;	// UTF-8
};

// An MPQ opening or closing, for new-style plugins' OnMPQChange. Noted while g_csDataLock is held, and told once it's released, on the thread that opened or closed the MPQ, so plugins can use the server then.
struct MPQNOTICE
{
	DWORD dwThreadID;
	DWORD dwChange;		// MPQDRAFT_MPQ_OPENED, MPQDRAFT_MPQ_CLOSING or MPQDRAFT_MPQ_CLOSED
	OPENMPQ mpq;
	DWORD dwPatchIndex;
};

// A thread telling the plugins of MPQ changes: the plugin it's telling now, and the changes a plugin made inside its OnMPQChange, which the others are told of once every plugin has been told of the change being told now. The plugin that made one is told of it at once.
struct MPQTELLING
{
	DWORD iCurrentPlugin = 0;
	// The change, and the plugin already told of it
	std::vector<std::pair<MPQNOTICE, DWORD> > nested;
};

// Required functions - will always be patched if MPQs are to be loaded
// As Storm has function names stripped, we have to identify the functions we want to use by ordinal. These are the ones that are present in every version of Storm and, so far, have been observed to have invariant ordinals.
const DWORD nOpenArchiveOrd = 0x10A;
const DWORD nCloseArchiveOrd = 0xFC;
const DWORD nOpenFileExOrd = 0x10C;

// Used only to read the patch MPQs for plugins, so they aren't required, though every Storm seen so far has them
const DWORD nGetFileSizeOrd = 0x109;
const DWORD nReadFileOrd = 0x10D;
const DWORD nCloseFileOrd = 0xFD;

// Non-required functions - if we can't get pointers, don't patch them!
// These functions are ones which are not present in every version of Storm. Thus we patch them if they're there, and ignore them if they're not.
const DWORD nLoadFileExOrd = 0x119;
const DWORD nOpenFileAsArchiveOrd = 0x125;
const DWORD nOpenPathAsArchiveOrd = 0x12C;

// What each new-style plugin gets in place of PluginServer: its own server, which
// knows the plugin's component number. The server is the first member, so the
// rest can be found from the pointer the plugin passes back.
struct PLUGINSERVER2ENTRY
{
	MPQDRAFTSERVER2 server;
	DWORD dwComponentID;
};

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

// What new-style plugins are told they're used with, through their servers. Set up by DescribeGame, then constant. The strings mustn't move once pointed to.
// Never freed, like hostMPQs, as a plugin's hook can still read them, or call Report or GetPluginInterface, after this DLL is unloaded.
struct PLUGINTEXT
{
	std::string id, name, version;
	std::vector<PluginSetting> settings;
};

// The values of each new-style plugin's settings, by its place in the list of plugins. Set up by LoadPlugins, then constant. The strings mustn't move once pointed to.
// Never freed, as pluginTexts, since plugins are given pointers to them.
struct PLUGINSETTINGS
{
	std::vector<std::pair<std::string, std::string> > values;
	std::vector<MPQDRAFTSETTING2> settings;
};

// The most hooks PatchModuleFunctions puts in: 7 in Kernel32, 7 in Storm and 3 in User32
#define MAX_IMPORT_HOOKS 17

// The hooks to put in import tables in one pass, with their names for the log
struct IMPORTHOOKLIST
{
	IMPORTHOOK hooks[MAX_IMPORT_HOOKS];
	LPCSTR lpszNames[MAX_IMPORT_HOOKS];
	DWORD nHooks;
};

// A function plugins hook, with its chain (see PluginHooks.cpp)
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

// The game side's state, gathered by owner. Each member says whether it's
// constant once set up, or which lock guards it. Those that are never freed are
// so because the hooks, and plugins, can still be called after this DLL is
// unloaded: when the game exits, its own DLLs are unloaded after this one, and
// the hooks in their imports can still be called from them.

// The patch as this process has it. Set up as the process starts, by
// MPQDraftInitialize and LoadContext, then constant.
struct PROCESSPATCH
{
	// The patch context, constant until MPQDraftTerminate closes it, after which it's NULL. The hooks don't read it, as they can still be called then.
	HANDLE hPatchContext = NULL;
	const MPQDRAFTPATCHCONTEXT *lpPatchContext = NULL;
	// Whether the game is patched in this process only, from the context's MPQD_NO_SPAWNING
	BOOL bNoSpawning = FALSE;

	DWORD nShuntRemaining = 0;
	// Where this process is among those of the patch, as MPQDRAFTPATCHERDATA has it, and whether it's the patch target itself
	DWORD nProcessDepth = 0;
	DWORD nEarlierTargets = 0;
	char szParentPath[MPQDRAFT_MAX_PATH] = "";
	BOOL bIsThisPatchTarget = FALSE;
	// Whether this process runs the game's program, patched or not yet, as with a shunt count
	BOOL bIsTargetProgram = FALSE;
	// The event that keeps MPQDraft waiting while the game runs, or NULL if this process doesn't keep it waiting. See WaitForContextClose.
	HANDLE hRunning = NULL;

	// What operations should be done in this process. bLoadMPQs is cleared as MPQDraftTerminate closes down, with g_csDataLock held.
	BOOL bLoadMPQs = FALSE;
	BOOL bLoadPlugins = FALSE;
	// Whether reads that name an archive are sent through the priority chain instead. Only when loading MPQs, as it's there so that ours win.
	BOOL bRedirectReads = FALSE;

	// The file that collects what the plugins and we ourselves report, copied from the patch context. Empty if nothing collects the reports.
	char szReportFile[MPQDRAFT_MAX_PATH] = "";
};
extern PROCESSPATCH g_patch;

// Storm, and its functions, found by ordinal (see GetFunctionPointers): as the
// process starts, or when the game loads it later. Constant once found.
struct STORMSTATE
{
	// Whether Storm's archive functions are hooked: always when loading MPQs, and when loading plugins if the host has Storm, so that new-style plugins can be told which MPQs are open. Set once, when Storm is found.
	BOOL bWatchStorm = FALSE;
	// Whether Storm still has to be found, as it wasn't loaded when the game started, and the game may still load it with LoadLibrary. Only goes from TRUE to FALSE, which is done under g_csDataLock, with an interlocked write, so it can be read without the lock (see LocateLateStorm).
	BOOL bStormPending = FALSE;

	// The name and handle of Storm in this process
	LPCSTR lpszStormName = NULL;
	HMODULE hStormDLL = NULL;

	// The functions themselves
	SFileOpenArchivePtr SFileOpenArchive = NULL;
	SFileCloseArchivePtr SFileCloseArchive = NULL;
	SFileOpenFileExPtr SFileOpenFileEx = NULL;
	SFileGetFileSizePtr SFileGetFileSize = NULL;
	SFileReadFilePtr SFileReadFile = NULL;
	SFileCloseFilePtr SFileCloseFile = NULL;
	SFileLoadFileExPtr SFileLoadFileEx = NULL;
	SFileLoadFileEx2Ptr SFileLoadFileEx2 = NULL;
	SFileOpenFileAsArchivePtr SFileOpenFileAsArchive = NULL;
	SFileOpenPathAsArchivePtr SFileOpenPathAsArchive = NULL;

	// SFileLoadFileEx2's ordinal in Warcraft III's Storm. Diablo II's has it as 0x122, as the ordinals of Storm's newer functions differ between the two, and that one isn't looked for: the check that told the two Storms apart, by their base address, was never called.
	DWORD nLoadFileEx2Ord = 0x124;
};
extern STORMSTATE g_storm;

// The MPQs open in the game: ours, and the host's own. All of it is protected
// by g_csDataLock. Never freed.
struct OPENMPQS
{
	// Whether we've loaded our patch MPQs yet
	BOOL bMPQsLoaded = FALSE;
	// The ID the next MPQ opened gets. IDs start from 1, as 0 is never an MPQ's.
	DWORD dwNextMPQID = 1;
	// The MPQs opened and closed that the plugins are still to be told of, on the threads that did it
	std::vector<MPQNOTICE> pendingNotices;
	// The threads telling plugins of changes now, with what each is telling (see TellMPQChanges)
	std::map<DWORD, struct MPQTELLING *> tellingThreads;
	// Set once the plugins have loaded, and cleared as the game exits, so plugins are only told of changes in between
	BOOL bTellMPQChanges = FALSE;
	// The MPQs the host process has opened through our hooks. Our MPQs are loaded in MPQDraftInitialize, before any of the host's code runs, and unloaded when the host closes its last MPQ. If the host then opens an MPQ again, ours are loaded again. Handles are kept rather than counted, so that closing an MPQ we didn't see opened, such as through a function we don't hook, or a close that fails, can't unload ours early.
	std::vector<OPENMPQ> hostMPQs;
	// Set while the plugins are loading. MPQs opened then are the plugins' own, as none of the host's code has run yet, so they aren't counted: a plugin that opens and closes one of its own would otherwise unload ours before the game starts.
	BOOL bLoadingPlugins = FALSE;
	// Our own, by their place in the patch context, and the IDs plugins know them by
	DWORD nOpenPatchMPQs = 0;
	HANDLE hOpenPatchMPQs[MAX_PATCH_MPQS] = {};
	DWORD dwPatchMPQIDs[MAX_PATCH_MPQS] = {};
};
extern OPENMPQS &g_mpqs;

// The plugins loaded in the game. Set up by LoadPlugins, then constant. Never
// freed, as a plugin's hook can still read the texts, or call Report or
// GetPluginInterface, after this DLL is unloaded, and plugins are given
// pointers to the settings.
struct LOADEDPLUGINS
{
	// What old-style plugins get, which knows every module
	CPluginServer PluginServer;
	// What each new-style plugin gets in its place
	PLUGINSERVER2ENTRY PluginServers2[MAX_MPQDRAFT_PLUGINS] = {};
	// The number of plugins, the plugins, and their DLL handles
	DWORD nNumPlugins = 0;
	CPlugin *pPlugins[MAX_MPQDRAFT_PLUGINS] = {};
	HMODULE hPluginModules[MAX_MPQDRAFT_PLUGINS] = {};
	// What new-style plugins are told they're used with, through their servers. Set up by DescribeGame. The strings mustn't move once pointed to.
	std::string gameName, targetPath, gameVersion, parentPath;
	std::vector<PLUGINTEXT> pluginTexts;
	std::vector<MPQDRAFTPLUGININFO2> pluginInfos;
	// The values of each new-style plugin's settings, by its place in the list of plugins
	PLUGINSETTINGS PluginSettings2[MAX_MPQDRAFT_PLUGINS];
	// Why LoadPlugins failed, if it wasn't a plugin that stopped the game
	std::string pluginLoadError;
};
extern LOADEDPLUGINS &g_plugins;

// The functions plugins hook (see PluginHooks.cpp). The table only grows, and
// an entry is complete before the count that covers it is raised, so the hooks
// read it without a lock. Changes are made with g_csHookLock held.
struct PLUGINHOOKTABLE
{
	HOOKEDFUNCTION hookedFunctions[MAX_HOOKED_FUNCTIONS];
	// How many functions are hooked
	volatile LONG nHookedFunctions = 0;
	// Raised for each hook added
	volatile LONG nHookVersion = 0;
};
extern PLUGINHOOKTABLE g_hooks;

// MPQDraft's own hooks (see OwnHooks.cpp). Which are on depends on the patch,
// whether Storm is watched, and whether a plugin wants the game's window.
enum OWNHOOKKIND
{
	OWNHOOK_ALWAYS,		// Kernel32's, in every process of the game
	OWNHOOK_SPAWNING,	// Starting processes, unless they're left as they are (MPQD_NO_SPAWNING)
	OWNHOOK_STORM,		// Storm's that open and close archives, while Storm is watched
	OWNHOOK_REDIRECT,	// Storm's that open and read files, with extended redirection too
	OWNHOOK_WINDOWS		// User32's that show windows, once a plugin wants the game's
};

// Kernel32's functions we hook, as Kernel32 exports them, which FindKernelFunctions finds
struct KERNELFUNCTIONS
{
	FARPROC LoadLibraryA = NULL, LoadLibraryW = NULL, LoadLibraryExA = NULL, LoadLibraryExW = NULL;
	FARPROC GetProcAddress = NULL, ExitProcess = NULL, CreateProcessA = NULL;
};
extern KERNELFUNCTIONS g_kernel;

// Other shared state
// A crash being reported, for the whole process, whether in a plugin's call or anywhere else: the thread writing the report, and whether it's written. See BeginCrashReport.
struct CRASHREPORT
{
	volatile LONG dwReportingThread = 0;
	volatile LONG bReported = FALSE;
};
extern CRASHREPORT g_crashReport;

/*
	The locks, in the order they're taken: a thread holding one may wait for
	those below it, never for those above it.

	  g_csHookLock    Held while a plugin's hook is added (Server2HookFunction),
	                  which then puts it into every module, listing them, and so
	                  waits for the loader lock. So a plugin mustn't hook a
	                  function in its DllMain, nor from a hook called there.
	  The loader lock Windows' own, held in every DllMain and taken by
	                  LoadLibrary, GetModuleHandle, GetProcAddress and listing
	                  the modules. Our LoadLibrary hooks may be called with it
	                  held, by a DllMain, and take g_csDataLock under it.
	  g_csDataLock    Guards OPENMPQS, the plugins' interfaces, and Storm being
	                  found late. Storm's own locks come after it, as our Storm
	                  hooks call Storm with it held.

	So nothing that may wait for the loader lock is called with g_csDataLock
	held, and the plugins aren't called by us with it either: TellMPQChanges
	tells them once it's released. (A plugin's hook on a function Storm calls
	still runs under it, which is why our hooks can be entered with it held.)

	The functions that need g_csDataLock held, or not held, check it with
	RequireDataLock and RequireNoDataLock, which GameSideTests catch.
*/
extern CRITICAL_SECTION g_csDataLock;
extern CRITICAL_SECTION g_csHookLock;

// Whether this thread holds g_csDataLock
BOOL ThisThreadHoldsDataLock();
// Called when a function that needs g_csDataLock is called without it, or one that mustn't be called with it is, with whether it was held. Unset, the debug log says so, and nothing else happens, as the game shouldn't end for it. Tests set it.
extern void (*g_pfnLockRuleBroken)(IN LPCSTR lpszFunction, IN BOOL bHeld);
void RequireDataLock(IN LPCSTR lpszFunction);
void RequireNoDataLock(IN LPCSTR lpszFunction);

// Holds g_csDataLock until it's released, or goes out of scope
class CDataLock
{
public:
	CDataLock() { EnterCriticalSection(&g_csDataLock); }
	~CDataLock() { Release(); }

	// Before the scope ends, such as to tell the plugins, or to end the game
	void Release()
	{
		if (!m_bHeld)
			return;
		m_bHeld = FALSE;
		LeaveCriticalSection(&g_csDataLock);
	}

private:
	CDataLock(const CDataLock &);
	CDataLock &operator=(const CDataLock &);

	BOOL m_bHeld = TRUE;
};
extern LPTOP_LEVEL_EXCEPTION_FILTER pfnPreviousCrashFilter;
extern LPCSTR lpszStormNames[];
extern HMODULE hKernel32;
extern HMODULE hUser32;
extern BOOL bWatchWindows;
extern FARPROC fnCreateWindowExA;
extern FARPROC fnCreateWindowExW;
extern FARPROC fnShowWindow;

// Functions one part calls in another
LPCSTR BaseName(IN LPCSTR lpszPath);
// Errors of our own: see "Telling why the patch failed" below
void ReportOwnError(IN LPCSTR lpszFile, IN const std::string &message);
void FatalGameError(IN const std::string &message);
void WriteGameNote(IN const char *lpszNote);
void ReportStormNeverLoaded();
std::string SystemMessage(IN DWORD dwError);
LONG WINAPI GameCrashFilter(IN EXCEPTION_POINTERS *lpPointers);
// Whether this thread is to report the crash it's in, which only the first to crash is. One that crashes while another writes its report waits for it, a few seconds at most, so the game isn't ended before it's written. Once written, EndCrashReport.
BOOL BeginCrashReport();
void EndCrashReport();
BOOL LocateStorm();
BOOL GetFunctionPointers();
BOOL PatchModuleFunctions(IN HMODULE hModule);
void MPQDraftAbort();
void TellMPQChanges();
BOOL WINAPI PatchOpenArchive(IN LPCSTR lpFileName, IN DWORD dwMPQPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ);
BOOL WINAPI PatchCloseArchive(IN HANDLE hMPQ);
BOOL WINAPI PatchOpenFileEx(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, IN DWORD dwSearchScope, OUT HANDLE *lphFile);
BOOL WINAPI PatchLoadFileEx(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, OUT LPVOID *lplpFileData, OUT LPDWORD lpFileSize, DWORD dwParam5, IN DWORD dwSearchScope, DWORD dwParam7);
BOOL WINAPI PatchLoadFileEx2(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, OUT LPVOID *lplpFileData, OUT LPDWORD lpFileSize, DWORD dwParam5, IN DWORD dwSearchScope, DWORD dwParam7, DWORD dwParam8);
BOOL WINAPI PatchOpenFileAsArchive(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpszFileName, IN DWORD dwPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ);
BOOL WINAPI PatchOpenPathAsArchive(IN HANDLE hParentMPQ, IN LPCSTR lpszPath, IN DWORD nArchivePriority, DWORD dwUnused, OUT HANDLE *lphChildArchive);
void ShowPatchMPQError();
BOOL LoadPatchMPQs();
void WriteMPQInfo(OUT BYTE *lpInfo, IN DWORD cbMPQInfo, IN const OPENMPQ &mpq, IN DWORD dwPatchIndex);
BOOL WINAPI Server2GetOpenMPQs(IN const MPQDRAFTSERVER2 *lpServer, OUT MPQDRAFTMPQINFO2 *lpMPQs, IN DWORD cbMPQInfo, IN DWORD nMaxMPQs, OUT LPDWORD lpnMPQs);
BOOL WINAPI Server2ReadMPQFile(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwMPQID, IN LPCSTR lpszFileName, OUT LPVOID lpBuffer, IN DWORD nBufferSize, OUT LPDWORD lpnFileSize);
BOOL UnloadPatchMPQs();
const PLUGINSERVER2ENTRY *FindServer2(IN const MPQDRAFTSERVER2 *lpServer);
// The hooks plugins make through their servers (see PluginHooks.cpp): the hook that the module that called GetProcAddress from lpCaller should get for a function, or NULL if it isn't hooked, and putting the hooks into the import tables of every module.
FARPROC FindPluginHook(IN HMODULE hExporter, IN FARPROC pfnReal, IN void *lpCaller);
void ApplyPluginHooks();
void ReportPluginCrash(IN DWORD iPlugin, IN LPCSTR lpszCall, IN EXCEPTION_RECORD *lpRecord, IN CONTEXT *lpContext);
EXCEPTION_DISPOSITION __cdecl PluginCallHandler(IN EXCEPTION_RECORD *lpRecord, IN void *lpFrame, IN CONTEXT *lpContext, IN void * /*lpDispatcherContext*/);
void DescribePlugins(IN const MPQDRAFTPLUGINMODULE *lpModules, IN DWORD nModules, IN DWORD dwWhere, OUT std::vector<PLUGINTEXT> &texts);
void FindPluginSettings(IN CPluginServer &server, IN DWORD dwComponentID, IN const std::vector<PluginSetting> &declared, IN const std::string &targetPath, OUT PLUGINSETTINGS &found);
BOOL LoadPlugins(OUT BOOL *lpbStoppedByPlugin);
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
);
HWND WINAPI PatchCreateWindowExA(DWORD dwExStyle, LPCSTR lpClassName, LPCSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam);
HWND WINAPI PatchCreateWindowExW(DWORD dwExStyle, LPCWSTR lpClassName, LPCWSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam);
BOOL WINAPI PatchShowWindow(HWND hWnd, int nCmdShow);
void AddImportHook(IN OUT IMPORTHOOKLIST &list, IN HMODULE hExportModule, IN LPCSTR lpszName, IN FARPROC pfnOldFunction, IN FARPROC pfnNewFunction);
void PatchImportHooks(IN HMODULE hModule, IN OUT IMPORTHOOKLIST &list, IN LPCSTR lpszCaller);
BOOL FindWindowFunctions();
void WatchForGameWindow();
void WINAPI PatchExitProcess(IN DWORD nExitCode);
void LocateLateStorm();
// Patches a DLL just loaded, after looking for Storm, which it may have brought in
void PatchLoadedModule(HMODULE hModule);
HMODULE WINAPI PatchLoadLibraryA(IN LPCSTR lpFileName);
HMODULE WINAPI PatchLoadLibraryW(IN LPCWSTR lpFileName);
HMODULE WINAPI PatchLoadLibraryExA(IN LPCSTR lpFileName, HANDLE hFile, IN DWORD dwFlags);
HMODULE WINAPI PatchLoadLibraryExW(IN LPCWSTR lpFileName, HANDLE hFile, IN DWORD dwFlags);
FARPROC WINAPI PatchGetProcAddress(IN HMODULE hModule, IN LPCSTR lpProcName);
// Finds Kernel32 and its functions we hook. Returns FALSE if any is missing.
BOOL FindKernelFunctions();
// Adds our hooks that are on, or only those on the functions that show windows, to the list, leaving out functions the process hasn't got
void AddOwnHooks(IN OUT IMPORTHOOKLIST &list, IN BOOL bWindowsOnly);
// Our hook on the real function, if it's on, or NULL: in import tables and from GetProcAddress, or at the bottom of a plugin's chain
FARPROC FindOwnHook(IN FARPROC pfnReal, IN BOOL bForPluginChain);
BOOL WINAPI Server2HookFunction(IN const MPQDRAFTSERVER2 *lpServer, IN LPCSTR lpszModule, IN LPCSTR lpszFunction, IN FARPROC pfnHook, OUT FARPROC *lppfnOriginal);
HMODULE WINAPI Server2FindModule(IN const MPQDRAFTSERVER2 *lpServer, IN LPCSTR lpszModule);
void WriteReportTo(IN LPCSTR lpszFile, IN const GameReport &report);
void WINAPI Server2Report(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwSeverity, IN LPCSTR lpszMessage);

class CPluginCall
{
public:
	// iPlugin is the plugin's place in pPlugins, and lpszCall the name of the function called, which must stay valid
	CPluginCall(IN DWORD iPlugin, IN LPCSTR lpszCall)
	{
		m_frame.iPlugin = iPlugin;
		m_frame.lpszCall = lpszCall;
		NT_TIB *lpTib = (NT_TIB *)NtCurrentTeb();
		m_frame.record.Next = lpTib->ExceptionList;
		m_frame.record.Handler = (PEXCEPTION_ROUTINE)PluginCallHandler;
		lpTib->ExceptionList = &m_frame.record;
	}

	~CPluginCall()
	{
		((NT_TIB *)NtCurrentTeb())->ExceptionList = m_frame.record.Next;
	}

private:
	CPluginCall(const CPluginCall &);
	CPluginCall &operator=(const CPluginCall &);

	PLUGINCALLFRAME m_frame;
};

#endif // GAMESTATE_H
