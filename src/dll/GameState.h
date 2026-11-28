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
	DWORD dwChange;		// MPQDRAFT_MPQ_OPENED or MPQDRAFT_MPQ_CLOSED
	OPENMPQ mpq;
	DWORD dwPatchIndex;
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

// Shared state. Each says whether it's constant once set up, or which lock guards it.
extern CRITICAL_SECTION g_csDataLock;
extern CRITICAL_SECTION g_csHookLock;
extern HANDLE hPatchContext;
extern MPQDRAFTPATCHCONTEXT *lpPatchContext;
extern BOOL bNoSpawning;
extern DWORD nShuntRemaining;
extern DWORD nProcessDepth;
extern DWORD nEarlierTargets;
extern char szParentPath[MPQDRAFT_MAX_PATH];
extern BOOL bIsThisPatchTarget;
extern BOOL bIsTargetProgram;
extern HANDLE hRunning;
extern BOOL bLoadMPQs;
extern BOOL bWatchStorm;
extern BOOL bStormPending;
extern BOOL bRedirectReads;
extern char szReportFile[MPQDRAFT_MAX_PATH];
extern std::string pluginLoadError;
extern LPTOP_LEVEL_EXCEPTION_FILTER pfnPreviousCrashFilter;
extern std::vector<MPQNOTICE> &pendingNotices;
extern BOOL bTellMPQChanges;
extern BOOL bLoadingPlugins;
extern HANDLE hOpenPatchMPQs[MAX_PATCH_MPQS];
extern LPCSTR lpszStormNames[];
extern LPCSTR lpszStormName;
extern HMODULE hStormDLL;
extern SFileOpenArchivePtr SFileOpenArchive;
extern SFileCloseArchivePtr SFileCloseArchive;
extern SFileOpenFileExPtr SFileOpenFileEx;
extern SFileGetFileSizePtr SFileGetFileSize;
extern SFileReadFilePtr SFileReadFile;
extern SFileCloseFilePtr SFileCloseFile;
extern DWORD nLoadFileEx2Ord;
extern SFileLoadFileExPtr SFileLoadFileEx;
extern SFileLoadFileEx2Ptr SFileLoadFileEx2;
extern SFileOpenFileAsArchivePtr SFileOpenFileAsArchive;
extern SFileOpenPathAsArchivePtr SFileOpenPathAsArchive;
extern CPluginServer PluginServer;
extern PLUGINSERVER2ENTRY PluginServers2[MAX_MPQDRAFT_PLUGINS];
extern DWORD nNumPlugins;
extern CPlugin *pPlugins[MAX_MPQDRAFT_PLUGINS];
extern volatile LONG nHookedFunctions;
extern HMODULE hPluginModules[MAX_MPQDRAFT_PLUGINS];
extern std::vector<PLUGINTEXT> &pluginTexts;
extern HMODULE hKernel32;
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
void WriteMPQInfo(OUT BYTE *lpInfo, IN DWORD cbMPQInfo, IN DWORD dwMPQID, IN DWORD dwKind, IN DWORD dwPriority, IN DWORD dwPatchIndex, IN const std::string &fileName);
BOOL WINAPI Server2GetOpenMPQs(IN const MPQDRAFTSERVER2 *lpServer, OUT MPQDRAFTMPQINFO2 *lpMPQs, IN DWORD cbMPQInfo, IN DWORD nMaxMPQs, OUT LPDWORD lpnMPQs);
BOOL WINAPI Server2ReadMPQFile(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwMPQID, IN LPCSTR lpszFileName, OUT LPVOID lpBuffer, IN DWORD nBufferSize, OUT LPDWORD lpnFileSize);
BOOL UnloadPatchMPQs();
const PLUGINSERVER2ENTRY *FindServer2(IN const MPQDRAFTSERVER2 *lpServer);
FARPROC FindPluginHook(IN HMODULE hExporter, IN FARPROC pfnReal, IN void *lpCaller);
void ApplyPluginHooks();
void ReportPluginCrash(IN DWORD iPlugin, IN LPCSTR lpszCall, IN EXCEPTION_RECORD *lpRecord, IN CONTEXT *lpContext);
EXCEPTION_DISPOSITION __cdecl PluginCallHandler(IN EXCEPTION_RECORD *lpRecord, IN void *lpFrame, IN CONTEXT *lpContext, IN void * /*lpDispatcherContext*/);
void DescribePlugins(IN const MPQDRAFTPLUGINMODULE *lpModules, IN DWORD nModules, IN DWORD dwWhere, OUT std::vector<PLUGINTEXT> &texts);
void FindPluginSettings(IN CPluginServer &server, IN DWORD dwComponentID, IN const std::vector<PluginSetting> &declared, OUT PLUGINSETTINGS &found);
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
  LPSTARTUPINFO lpStartupInfo,			   // startup information
  LPPROCESS_INFORMATION lpProcessInformation // process information
);
HWND WINAPI PatchCreateWindowExA(DWORD dwExStyle, LPCSTR lpClassName, LPCSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam);
HWND WINAPI PatchCreateWindowExW(DWORD dwExStyle, LPCWSTR lpClassName, LPCWSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam);
BOOL WINAPI PatchShowWindow(HWND hWnd, int nCmdShow);
void AddImportHook(IN OUT IMPORTHOOKLIST &list, IN HMODULE hExportModule, IN LPCSTR lpszName, IN FARPROC pfnOldFunction, IN FARPROC pfnNewFunction);
void PatchImportHooks(IN HMODULE hModule, IN OUT IMPORTHOOKLIST &list, IN LPCSTR lpszCaller);
void AddWindowHooks(IN OUT IMPORTHOOKLIST &list);
BOOL FindWindowFunctions();
void WatchForGameWindow();
void WINAPI PatchExitProcess(IN DWORD nExitCode);
void LocateLateStorm();
HMODULE WINAPI PatchLoadLibraryA(IN LPCSTR lpFileName);
HMODULE WINAPI PatchLoadLibraryW(IN LPCWSTR lpFileName);
HMODULE WINAPI PatchLoadLibraryExA(IN LPCSTR lpFileName, HANDLE hFile, IN DWORD dwFlags);
HMODULE WINAPI PatchLoadLibraryExW(IN LPCWSTR lpFileName, HANDLE hFile, IN DWORD dwFlags);
FARPROC WINAPI PatchGetProcAddress(IN HMODULE hModule, IN LPCSTR lpProcName);
BOOL WINAPI Server2HookFunction(IN const MPQDRAFTSERVER2 *lpServer, IN LPCSTR lpszModule, IN LPCSTR lpszFunction, IN void *lpHook, OUT void **lplpOriginal);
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

#endif // GAMESTATE_H
