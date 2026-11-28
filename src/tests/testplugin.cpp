/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testplugin.cpp : A plugin for the unit tests, which can misbehave on request.
//
// It's built twice: as TestPlugin.dll, an old-style plugin exporting
// GetMPQDraftPlugin, and as TestPlugin2.dll, a new-style plugin exporting only
// GetMPQDraftPlugin2. The two are named "Test plugin" and "Test plugin 2", the
// latter in its description (testplugin2.ini). It's also built as other
// new-style plugins, with other descriptions or none; see CMakeLists.txt.
//
// MPQDRAFT_TEST_MODULES says how many modules GetModules reports when asked for
// the count, and how many it then returns, as "count,returned". Without it, the
// plugin has no modules. MPQDRAFT_TEST_COUNT_FAILS makes the old-style plugin's
// GetModules fail when asked for the count. MPQDRAFT_TEST_UNTERMINATED makes it fill the file names
// without ending them. MPQDRAFT_TEST_ABORT makes InitializePlugin fail, and
// MPQDRAFT_TEST_STRUCT_SIZE sets the new-style plugin's cbSize, and
// MPQDRAFT_TEST_NO_INIT leaves out its InitializePlugin, which isn't optional.
//
// MPQDRAFT_TEST_MODULES_THREAD makes either plugin report the thread each call
// of GetModules comes on, as "modules.thread=<thread ID>".
//
// The new-style plugin has as many modules as the first number in
// MPQDRAFT_TEST_MODULES, and keeps to the capacity it's given.
// MPQDRAFT_TEST_FIRST_MODULE_ID gives its first module that ID, as a number
// in C's notation, such as 0xFFFF0000.
// MPQDRAFT_TEST_MODULE_ID_ZERO gives either plugin's first module the ID 0,
// which is the plugin's own. MPQDRAFT_TEST_SAME_MODULE_IDS gives all of either
// plugin's modules the ID 1, and MPQDRAFT_TEST_SAME_MODULE_FILES gives them
// all the first one's file name.
//
// MPQDRAFT_TEST_ON_EXIT gives the new-style plugin an OnGameExit, which reports
// "plugin.gameexit=1", and then reads patch.txt through Storm, as
// "plugin.gameexit.read=<contents>", or "(none)" if it can't. Otherwise it's left out. The old-style plugin's
// TerminatePlugin reports "plugin.terminated=1", which should never happen.
//
// MPQDRAFT_TEST_GUARDED puts the new-style plugin's structure at the very end of
// its memory, with only its first-version size, so MPQDraft crashes if it reads
// past what the plugin says it has.
//
// MPQDRAFT_TEST_CANT_PATCH makes CanPatchExecutable return FALSE in either
// plugin. The new-style plugin otherwise leaves it out. With the value "ask",
// the new-style plugin has it, and it returns TRUE. Its CanPatchExecutable
// reports the program it's asked about as "canpatch.program=<file name>", and
// the process as "canpatch.pid=<ID>". After it has refused, GetErrorMessage
// gives "Wrong game version" rather than "No file chosen".
// MPQDRAFT_TEST_NO_MESSAGE leaves out the new-style plugin's GetErrorMessage.
//
// MPQDRAFT_TEST_NOT_READY makes ReadyForPatch return FALSE, and the new-style
// plugin's CheckReady report the error "No file chosen". MPQDRAFT_TEST_WARN
// makes CheckReady report two warnings, "Untested game version" and "Café".
// MPQDRAFT_TEST_LONG_WARNING makes it report a warning of 4095 'a's, then "é"
// and "b", so that the é is across the 4096th byte.
// CheckReady also reports what it's told, as "ready.<what>=<value>"; see
// checkReady2, and its settings as "ready.settings=<name>=<value>|...".
// MPQDRAFT_TEST_NO_CHECK leaves out CheckReady.
//
// MPQDRAFT_TEST_TEXT puts a non-English letter in the names and module file
// names: "latin" for an e with an acute accent, and "cyrillic" for the letter
// zhe. The old-style plugin uses code page 1252, which only has the first, and
// the new-style plugin UTF-8.
//
// MPQDRAFT_TEST_INIT_READ makes either plugin read patch.txt through Storm when
// it's initialized in a game, and report "plugin.init.read=<contents>", or
// "(none)" if it can't.
//
// MPQDRAFT_TEST_EXIT_ARCHIVE names an archive that the new-style plugin opens
// and closes through Storm in OnGameExit, reporting "plugin.gameexit.archive=1",
// or 0 if it can't.
//
// MPQDRAFT_TEST_OPEN_MPQS makes the new-style plugin list the open MPQs, and
// read the file it names from each, when it's initialized in a game, and again
// in OnGameExit if it has one. It reports, with the prefix "plugin.init" or
// "plugin.gameexit":
//   <prefix>.open=<kind>:<priority>:<mpq>:<patch index>=<contents>|...  Each
//                    MPQ, in the order given, by its kind ("patch", "file",
//                    "inmpq" or "path"), its file name without a folder, its
//                    patch index or "-", and the file's contents, "(none)"
//                    if it doesn't have the file, or "(error <code>)"
//   <prefix>.open.count=<count>  The number of MPQs, from asking without a
//                    buffer
//   <prefix>.open.small=refused:<count>  What happened when asking with room
//                    for one fewer
//   <prefix>.open.ids=distinct  Whether every ID is unique and not 0, or
//                    "repeated"
//   <prefix>.open.badid=invalid  What happened when reading from MPQ ID 0
//   <prefix>.open.read.size=<size>  The size of the file in the first MPQ listed,
//                    from asking without a buffer, or why it failed
//   <prefix>.open.read.small=refused:<size>  What happened when reading it from
//                    the first MPQ listed into a 1-byte buffer
//   plugin.gameexit.open.stale=<contents>  What happened in OnGameExit when
//                    reading from the first MPQ listed at initialization, by
//                    the ID it had then, "invalid" if it has closed
//
// MPQDRAFT_TEST_MPQ_CHANGES gives the new-style plugin an OnMPQChange, which
// reads the file it names from the MPQ, and reports every change so far as
// "plugin.mpqchanges=<change>:<kind>:<priority>:<mpq>:<patch index>=<contents>|...",
// as for MPQDRAFT_TEST_OPEN_MPQS, with the change "opened" or "closed", and the
// contents "invalid" if the MPQ can't be read.
//
// MPQDRAFT_TEST_WINDOW gives the new-style plugin an OnGameWindow, which
// reports "plugin.window=<title>:visible", or ":hidden" if the window isn't
// visible, "plugin.window.thread=main" if it's called on the thread that
// InitializePlugin was, or "other", and "plugin.window.mpqs=<count>", the
// number of open MPQs the server gives then.
//
// MPQDRAFT_TEST_INIT_WINDOW makes either plugin show a window of its own when
// it's initialized in a game, reporting "plugin.init.window=1" if it's visible.
//
// MPQDRAFT_TEST_REPORTS makes the new-style plugin report to MPQDraft through
// its server when it's initialized in a game: the error "Missing file", the
// warning "Old version", the information "Started", then "Caf<e acute>" on two
// lines with a tab and a backslash, as "Caf<e acute>\n\tsecond\\line", a
// message with the severity 99, "Unknown severity", and a NULL message. In
// OnGameExit, if it has one, it reports the information "Exiting". It adds
// "plugin.report=called" to the test's own report, or "unsupported" if the
// server has no Report.
//
// MPQDRAFT_TEST_CRASH makes the plugin write to memory it can't, in the call
// it names: "entry" for GetMPQDraftPlugin or GetMPQDraftPlugin2, "init" for
// InitializePlugin, and for the new-style plugin, which then has the function,
// "mpq" for OnMPQChange, "window" for OnGameWindow and "exit" for OnGameExit.
// "handled" makes InitializePlugin cause an exception that's handled inside the
// call, by IsBadReadPtr, and report "plugin.handled=1" after it. "thread"
// makes InitializePlugin start a thread of the plugin's own, which crashes.
// MPQDRAFT_TEST_CRASH_ONLY names the file of the only plugin that's to crash,
// such as "TestPlugin.dll", when several are loaded.
//
// MPQDRAFT_TEST_HOOK makes the new-style plugin hook functions through its
// server when it's initialized in a game. It's a list of what to hook:
//   "openfile" hooks Storm's SFileOpenFileEx, by its ordinal. Each call adds
//   "hook.call=<the plugin's file name>:<the file asked for>" to the report.
//   If MPQDRAFT_TEST_HOOK_RENAME is "<from>><to>", the hook asks for <to>
//   when the game asks for <from>.
//   "onmpq" makes the "openfile" hook when the first MPQ opens instead
//   "exit" hooks Kernel32's ExitProcess, reporting "hook.exit=1" when called
//   "window" hooks User32's CreateWindowExA, reporting "hook.window=<title>"
//   "errors" tries hooks that should be refused, reporting the error codes as
//   "hook.error.<case>=<code>", or "hooked" if it worked: "nomodule" for a
//   DLL that isn't loaded, "nofunction" for a function Kernel32 hasn't got,
//   "nohook" and "nooriginal" for those parameters as NULL, "noserver" for a
//   NULL server, "twice" for SFileOpenFileEx again with another hook, and
//   "shared" for the SFileOpenFileEx hook on another function.
// Each hook made is reported as "plugin.hook.<what>=1", or "error <code>". If
// the server has no HookFunction, it reports "plugin.hook=unsupported".
//
// MPQDRAFT_TEST_INTERFACE makes the new-style plugin use the interfaces
// plugins provide for each other, when it's initialized in a game. It's a
// list:
//   "provide" provides versions 1 and 2 of an interface, whose one function
//   gives "<the plugin's file name>:v<version>". Each is reported as
//   "plugin.interface.provide.<version>=1", or "error <code>".
//   "errors" tries what should be refused, reporting the error codes as
//   "interface.error.<case>=<code>", or "worked": "twice" for version 1
//   again, "nointerface" for a NULL interface, "noserver" and "getnoserver"
//   for providing and getting with a NULL server, and "getnoid" for getting
//   with a NULL ID. "interface.error.twice.kept" is what the plugin's own
//   version 1 gives afterwards. Then it provides versions from 1000 until
//   it's refused, reporting "interface.error.full=<how many worked>:<code>".
// MPQDRAFT_TEST_INTERFACE_FROM is the ID of a plugin whose interface the
// plugin asks for when it's initialized, and again when the game exits, in
// the version MPQDRAFT_TEST_INTERFACE_VERSION gives, or else 1. It reports
// "interface.init=<own file name>:<what the interface's function gives>" and
// "interface.exit=" likewise, or "<own file name>:error <code>". If the
// server has no such functions, it reports "plugin.interface=unsupported".
//
// MPQDRAFT_TEST_INIT_ARCHIVE makes either plugin open the archive it names
// through Storm when it's initialized in a game, and close it again, reporting
// "plugin.init.archive=1" if both worked.
//
// When it's initialized in a game, it adds lines to the file named by
// MPQDRAFT_TEST_REPORT: "plugin.initialized=1", and for the new-style plugin,
// "plugin.server=valid" if it got a usable server, "plugin.ownmodule=found"
// if the server could find the plugin's own file, as module 0, and
// "plugin.smallbuffer=refused" if the server refused to write the file name to
// a buffer too small for it. If the plugin's own path has an e with an acute
// accent in UTF-8, it reports "plugin.ownmodule.utf8=1". It also reports the
// file name it found for itself, as "plugin.ownmodule.file=<name>".
//
// In the game, the new-style plugin reports what its server says it's used
// with, as CheckReady does below: "game.game=<game>", "game.target=<file name>",
// "game.version=<version>", "game.plugins=<id>:<name>:<version>|..." and
// "game.settings=<name>=<value>|...". File settings are given as the file's
// contents, or "(missing <path>)" if it can't be read.
//
// MPQDRAFT_TEST_PREPARE gives the new-style plugin a PrepareGame, which reports
// the process and thread it's called in as "launch.pid=<ID>" and
// "launch.thread=<ID>", the host it last got as
// "launch.where=setup" or "launch.where=game" and "launch.language=<language>",
// and what it's told, as the game's lines above: "launch.game", "launch.target",
// "launch.version", "launch.mpqs=<file name>|...", "launch.plugins",
// "launch.settings" and "launch.ownmodule.file". With the value "fail", it
// then reports the error "Not prepared" to MPQDraft and stops the game, with
// "silentfail" it stops the game without reporting anything, and with "warn"
// it reports the warning "Barely prepared". If MPQDRAFT_TEST_PREPARE_FILE
// names a file, PrepareGame writes "prepared" to it, and the plugin reports
// what the file has as "plugin.prepared=<contents>" when it's initialized in
// the game.
//
// The new-style plugin also reports the host it got from GetMPQDraftPlugin2, as
// "host.version=<version>", "host.language=<language>" and "host.where=setup"
// or "host.where=game", both
// in the wizards and in the game.

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "core/MPQDraftPlugin.h"

static const DWORD TEST_PLUGIN_ID = 0x54455354;

static bool isSet(const char* lpszName)
{
	return GetEnvironmentVariableA(lpszName, NULL, 0) != 0;
}

static void report(const char* lpszLine)
{
	char szPath[MAX_PATH] = "";
	if (GetEnvironmentVariableA("MPQDRAFT_TEST_REPORT", szPath, sizeof(szPath)))
	{
		FILE* pFile = fopen(szPath, "a");
		if (pFile)
		{
			fprintf(pFile, "%s\n", lpszLine);
			fclose(pFile);
		}
	}
}

// Whether MPQDRAFT_TEST_CRASH names this call
static bool crashesIn(const char* lpszCall)
{
	char szCall[32] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_CRASH", szCall, sizeof(szCall));
	if (strcmp(szCall, lpszCall))
		return false;

	char szOnly[MAX_PATH] = "";
	if (!GetEnvironmentVariableA("MPQDRAFT_TEST_CRASH_ONLY", szOnly, sizeof(szOnly)))
		return true;

	// Only in the copy of the plugin with that file name
	HMODULE hModule = NULL;
	char szPath[MAX_PATH] = "";
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&isSet, &hModule);
	GetModuleFileNameA(hModule, szPath, sizeof(szPath));
	const char* lpszBaseName = strrchr(szPath, '\\') ? strrchr(szPath, '\\') + 1 : szPath;
	return !_stricmp(lpszBaseName, szOnly);
}

static void crashIfAskedIn(const char* lpszCall)
{
	if (!crashesIn(lpszCall))
		return;

	// Address 0 can't be relied on to fail: Wine can leave it writable
	int* volatile lpNoAccess = (int*)VirtualAlloc(NULL, 4096, MEM_COMMIT, PAGE_NOACCESS);
	*lpNoAccess = 1;
}

// A thread of the plugin's own, which no call of MPQDraft's is around
static DWORD WINAPI crashingThread(LPVOID)
{
	Sleep(200);
	report("plugin.thread=1");
	crashIfAskedIn("thread");
	return 0;
}

static void getModuleCounts(DWORD& count, DWORD& returned)
{
	char szValue[64] = "";
	unsigned long first = 0, second = 0;
	if (GetEnvironmentVariableA("MPQDRAFT_TEST_MODULES", szValue, sizeof(szValue)))
		sscanf(szValue, "%lu,%lu", &first, &second);
	count = first;
	returned = second;
}

// The letter MPQDRAFT_TEST_TEXT asks for, in UTF-8 or code page 1252
static const char* testLetter(bool bUtf8)
{
	char szValue[16] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_TEXT", szValue, sizeof(szValue));
	if (!strcmp(szValue, "latin"))
		return bUtf8 ? "\xC3\xA9" : "\xE9";
	if (!strcmp(szValue, "cyrillic") && bUtf8)
		return "\xD0\x96";
	return "";
}

// --- What both kinds of plugin do --------------------------------------------

static BOOL WINAPI identify(LPDWORD lpdwPluginID)
{
	*lpdwPluginID = TEST_PLUGIN_ID;
	return TRUE;
}

static void reportModulesThread()
{
	if (isSet("MPQDRAFT_TEST_MODULES_THREAD"))
		report(("modules.thread=" + std::to_string(GetCurrentThreadId())).c_str());
}

static BOOL WINAPI getModules(MPQDRAFTPLUGINMODULE* lpModules, LPDWORD lpnNumModules)
{
	reportModulesThread();

	DWORD count, returned;
	getModuleCounts(count, returned);

	if (!lpModules)
	{
		if (isSet("MPQDRAFT_TEST_COUNT_FAILS"))
			return FALSE;
		*lpnNumModules = count;
		return TRUE;
	}

	const bool bUnterminated = isSet("MPQDRAFT_TEST_UNTERMINATED");
	for (DWORD i = 0; i < returned; i++)
	{
		lpModules[i].dwComponentID = 0;
		lpModules[i].dwModuleID = i == 0 && isSet("MPQDRAFT_TEST_MODULE_ID_ZERO") ? 0 : i + 1;
		if (isSet("MPQDRAFT_TEST_SAME_MODULE_IDS"))
			lpModules[i].dwModuleID = 1;
		lpModules[i].bExecute = isSet("MPQDRAFT_TEST_EXECUTE_MODULES") ? TRUE : FALSE;
		if (bUnterminated)
			memset(lpModules[i].szModuleFileName, 'x', sizeof(lpModules[i].szModuleFileName));
		else
			sprintf(lpModules[i].szModuleFileName, "module%lu.dat", isSet("MPQDRAFT_TEST_SAME_MODULE_FILES") ? 1UL : (unsigned long)i + 1);
	}

	*lpnNumModules = returned;
	return TRUE;
}

static void readThroughStorm(const char* lpszName, char* lpszContents, DWORD nSize);
static bool openAndCloseThroughStorm(const char* lpszArchive);

// The thread the plugin was initialized on
static DWORD g_dwInitThreadID = 0;

static BOOL initialize()
{
	report("plugin.initialized=1");
	g_dwInitThreadID = GetCurrentThreadId();
	crashIfAskedIn("init");
	if (crashesIn("thread"))
		CloseHandle(CreateThread(NULL, 0, crashingThread, NULL, 0, NULL));
	if (crashesIn("handled"))
	{
		IsBadReadPtr(NULL, 1);
		report("plugin.handled=1");
	}
	if (isSet("MPQDRAFT_TEST_INIT_WINDOW"))
	{
		const HWND hWnd = CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, "STATIC", "plugin", WS_POPUP | WS_VISIBLE, 0, 0, 1, 1, NULL, NULL, NULL, NULL);
		report(hWnd && IsWindowVisible(hWnd) ? "plugin.init.window=1" : "plugin.init.window=0");
	}
	if (isSet("MPQDRAFT_TEST_INIT_READ"))
	{
		char szContents[256];
		readThroughStorm("patch.txt", szContents, sizeof(szContents));
		char szLine[300];
		snprintf(szLine, sizeof(szLine), "plugin.init.read=%s", szContents);
		report(szLine);
	}
	char szArchive[MAX_PATH] = "";
	if (GetEnvironmentVariableA("MPQDRAFT_TEST_INIT_ARCHIVE", szArchive, sizeof(szArchive)))
		report(openAndCloseThroughStorm(szArchive) ? "plugin.init.archive=1" : "plugin.init.archive=0");
	return isSet("MPQDRAFT_TEST_ABORT") ? FALSE : TRUE;
}

// Reports "plugin.loaded=1" whenever the DLL is loaded to run, to check that
// reading a plugin's description doesn't run it, and "plugin.unloaded=1" when
// it's unloaded again, other than when its process ends
BOOL WINAPI DllMain(HINSTANCE, DWORD dwReason, LPVOID lpReserved)
{
	if (dwReason == DLL_PROCESS_ATTACH)
		report("plugin.loaded=1");
	else if (dwReason == DLL_PROCESS_DETACH && !lpReserved)
		report("plugin.unloaded=1");
	return TRUE;
}

// --- Old style ----------------------------------------------------------------

class TestPlugin : public IMPQDraftPlugin
{
public:
	// Report "plugin.identified=1" and "plugin.named=1", as 2009 only asked these outside the game
	BOOL WINAPI Identify(LPDWORD lpdwPluginID) override
	{
		report("plugin.identified=1");
		return identify(lpdwPluginID);
	}
	BOOL WINAPI GetPluginName(LPSTR lpszPluginName, DWORD nNameBufferLength) override
	{
		report("plugin.named=1");
		snprintf(lpszPluginName, nNameBufferLength, "Test plugin%s", testLetter(false));
		return TRUE;
	}
	BOOL WINAPI CanPatchExecutable(LPCSTR) override { return isSet("MPQDRAFT_TEST_CANT_PATCH") ? FALSE : TRUE; }
	BOOL WINAPI Configure(HWND) override { return TRUE; }
	BOOL WINAPI ReadyForPatch() override { return isSet("MPQDRAFT_TEST_NOT_READY") ? FALSE : TRUE; }
	BOOL WINAPI GetModules(MPQDRAFTPLUGINMODULE* lpModules, LPDWORD lpnNumModules) override { return getModules(lpModules, lpnNumModules); }
	BOOL WINAPI InitializePlugin(IMPQDraftServer*) override { return initialize(); }
	BOOL WINAPI TerminatePlugin() override
	{
		report("plugin.terminated=1");
		return TRUE;
	}
};

static TestPlugin g_plugin;

extern "C" BOOL WINAPI TestPluginEntry(IMPQDraftPlugin** lppMPQDraftPlugin)
{
	crashIfAskedIn("entry");
	*lppMPQDraftPlugin = &g_plugin;
	return TRUE;
}

// --- New style ----------------------------------------------------------------

// The host from GetMPQDraftPlugin2, which stays valid while the plugin is loaded
static const MPQDRAFTHOST2* g_lpHost = NULL;

// Also reports the language it's told then, as "host.language.now=<language>"
static BOOL WINAPI getModules2(MPQDRAFTMODULE2* lpModules, DWORD nCapacity, LPDWORD lpnModules)
{
	reportModulesThread();

	if (g_lpHost && g_lpHost->cbSize >= MPQDRAFTHOST2_SIZE_V1)
	{
		char szLine[64];
		snprintf(szLine, sizeof(szLine), "host.language.now=%s", g_lpHost->szLanguage);
		report(szLine);
	}

	DWORD count, returned;
	getModuleCounts(count, returned);

	*lpnModules = count;
	if (!lpModules)
		return TRUE;
	if (count > nCapacity)
		return FALSE;

	const bool bUnterminated = isSet("MPQDRAFT_TEST_UNTERMINATED");
	for (DWORD i = 0; i < count; i++)
	{
		lpModules[i].dwModuleID = i == 0 && isSet("MPQDRAFT_TEST_MODULE_ID_ZERO") ? 0 : i + 1;
		char szFirstID[32] = "";
		if (i == 0 && GetEnvironmentVariableA("MPQDRAFT_TEST_FIRST_MODULE_ID", szFirstID, sizeof(szFirstID)))
			lpModules[i].dwModuleID = (DWORD)strtoul(szFirstID, NULL, 0);
		if (isSet("MPQDRAFT_TEST_SAME_MODULE_IDS"))
			lpModules[i].dwModuleID = 1;
		if (bUnterminated)
			memset(lpModules[i].szFileName, 'x', sizeof(lpModules[i].szFileName));
		else
			sprintf(lpModules[i].szFileName, "module%s%lu.dat", testLetter(true), isSet("MPQDRAFT_TEST_SAME_MODULE_FILES") ? 1UL : (unsigned long)i + 1);
	}
	return TRUE;
}

// The server from InitializePlugin, which stays valid while the game runs
static const MPQDRAFTSERVER2* g_lpServer = NULL;

static void reportOpenMPQs(const char* lpszPrefix);

static void reportGameContext(const MPQDRAFTSERVER2* lpServer)
{
	if (!lpServer || lpServer->cbSize < MPQDRAFTSERVER2_SIZE_V1)
	{
		report("game.game=unsupported");
		return;
	}

	report(("game.game=" + std::string(lpServer->lpszGame)).c_str());
	const char* lpszTarget = lpServer->lpszTargetPath;
	report(("game.target=" + std::string(strrchr(lpszTarget, '\\') ? strrchr(lpszTarget, '\\') + 1 : lpszTarget)).c_str());
	report(("game.version=" + std::string(lpServer->lpszGameVersion)).c_str());

	char szProcess[64];
	snprintf(szProcess, sizeof(szProcess), "game.depth=%lu", (unsigned long)lpServer->nProcessDepth);
	report(szProcess);
	snprintf(szProcess, sizeof(szProcess), "game.earlier=%lu", (unsigned long)lpServer->nEarlierGameProcesses);
	report(szProcess);
	const char* lpszParent = lpServer->lpszParentPath;
	report(("game.parent=" + std::string(strrchr(lpszParent, '\\') ? strrchr(lpszParent, '\\') + 1 : lpszParent)).c_str());

	std::string line = "game.plugins=";
	for (DWORD i = 0; i < lpServer->nPlugins; i++)
	{
		const MPQDRAFTPLUGININFO2* lpInfo = (const MPQDRAFTPLUGININFO2*)((const BYTE*)lpServer->lpPlugins + i * lpServer->cbPluginInfo);
		line += (i ? "|" : "") + std::string(lpInfo->lpszID) + ":" + lpInfo->lpszName + ":" + lpInfo->lpszVersion;
	}
	report(line.c_str());

	line = "game.settings=";
	for (DWORD i = 0; i < lpServer->nSettings; i++)
	{
		const MPQDRAFTSETTING2* lpSetting = (const MPQDRAFTSETTING2*)((const BYTE*)lpServer->lpSettings + i * lpServer->cbSetting);
		std::string value = lpSetting->lpszValue;
		if (!strcmp(lpSetting->lpszName, "mod_file") && !value.empty())
		{
			FILE* pFile = fopen(value.c_str(), "rb");
			char szContents[256] = "";
			const size_t nRead = pFile ? fread(szContents, 1, sizeof(szContents) - 1, pFile) : 0;
			if (pFile)
				fclose(pFile);
			value = pFile ? std::string(szContents, nRead) : "(missing " + value + ")";
		}
		line += (i ? "|" : "") + std::string(lpSetting->lpszName) + "=" + value;
	}
	report(line.c_str());
}

static bool hooks(const char* lpszWhat);
static void makeHooks();
static void makeOpenFileHook();
static void useInterfaces();
static void askForInterface(const char* lpszKey);

static BOOL WINAPI initializePlugin2(const MPQDRAFTSERVER2* lpServer)
{
	g_lpServer = lpServer;
	if (lpServer && lpServer->cbSize >= MPQDRAFTSERVER2_SIZE_V1 && lpServer->GetPluginModule)
	{
		report("plugin.server=valid");

		char szModule[MPQDRAFT_MAX_PATH] = "";
		report(lpServer->GetPluginModule(lpServer, 0, szModule, sizeof(szModule)) && strstr(szModule, "TestPlugin2.dll")
			? "plugin.ownmodule=found" : "plugin.ownmodule=missing");
		if (strstr(szModule, "\xC3\xA9"))
			report("plugin.ownmodule.utf8=1");
		if (szModule[0])
		{
			const char* lpszBaseName = strrchr(szModule, '\\') ? strrchr(szModule, '\\') + 1 : szModule;
			char szLine[MPQDRAFT_MAX_PATH + 32];
			snprintf(szLine, sizeof(szLine), "plugin.ownmodule.file=%s", lpszBaseName);
			report(szLine);
		}

		char szSmall[8] = "";
		report(lpServer->GetPluginModule(lpServer, 0, szSmall, sizeof(szSmall))
			? "plugin.smallbuffer=written" : "plugin.smallbuffer=refused");
	}
	reportOpenMPQs("plugin.init");
	reportGameContext(lpServer);
	char szPrepared[MAX_PATH] = "";
	if (GetEnvironmentVariableA("MPQDRAFT_TEST_PREPARE_FILE", szPrepared, sizeof(szPrepared)))
	{
		FILE* pFile = fopen(szPrepared, "rb");
		char szContents[64] = "";
		const size_t nRead = pFile ? fread(szContents, 1, sizeof(szContents) - 1, pFile) : 0;
		if (pFile)
			fclose(pFile);
		report(("plugin.prepared=" + std::string(szContents, nRead)).c_str());
	}
	makeHooks();
	useInterfaces();
	if (isSet("MPQDRAFT_TEST_REPORTS"))
	{
		if (lpServer && lpServer->cbSize >= MPQDRAFTSERVER2_SIZE_V1 && lpServer->Report)
		{
			lpServer->Report(lpServer, MPQDRAFT_REPORT_ERROR, "Missing file");
			lpServer->Report(lpServer, MPQDRAFT_REPORT_WARNING, "Old version");
			lpServer->Report(lpServer, MPQDRAFT_REPORT_INFO, "Started");
			lpServer->Report(lpServer, MPQDRAFT_REPORT_INFO, "Caf\xC3\xA9\n\tsecond\\line");
			lpServer->Report(lpServer, 99, "Unknown severity");
			lpServer->Report(lpServer, MPQDRAFT_REPORT_INFO, NULL);
			report("plugin.report=called");
		}
		else
			report("plugin.report=unsupported");
	}
	return initialize();
}

// Reads a file through Storm the way a game would, from whichever archive Storm
// chooses. Storm's functions are only exported by ordinal.
static void readThroughStorm(const char* lpszName, char* lpszContents, DWORD nSize)
{
	typedef BOOL (WINAPI *OpenFileExPtr)(HANDLE, LPCSTR, DWORD, HANDLE*);
	typedef BOOL (WINAPI *ReadFilePtr)(HANDLE, LPVOID, DWORD, LPDWORD, LPVOID);
	typedef BOOL (WINAPI *CloseFilePtr)(HANDLE);

	strcpy(lpszContents, "(none)");
	HMODULE hStorm = GetModuleHandleA("Storm.dll");
	if (!hStorm)
		return;

	OpenFileExPtr pfnOpen = (OpenFileExPtr)GetProcAddress(hStorm, MAKEINTRESOURCEA(268));
	ReadFilePtr pfnRead = (ReadFilePtr)GetProcAddress(hStorm, MAKEINTRESOURCEA(269));
	CloseFilePtr pfnClose = (CloseFilePtr)GetProcAddress(hStorm, MAKEINTRESOURCEA(253));
	HANDLE hFile = NULL;
	if (!pfnOpen || !pfnRead || !pfnClose || !pfnOpen(NULL, lpszName, 0, &hFile))
		return;

	DWORD nRead = 0;
	pfnRead(hFile, lpszContents, nSize - 1, &nRead, NULL);
	pfnClose(hFile);
	lpszContents[nRead] = '\0';
}

// Opens an archive of the plugin's own and closes it again, as a plugin might
// to read its own data
static bool openAndCloseThroughStorm(const char* lpszArchive)
{
	typedef BOOL (WINAPI *OpenArchivePtr)(LPCSTR, DWORD, DWORD, HANDLE*);
	typedef BOOL (WINAPI *CloseArchivePtr)(HANDLE);

	HMODULE hStorm = GetModuleHandleA("Storm.dll");
	if (!hStorm)
		return false;

	OpenArchivePtr pfnOpen = (OpenArchivePtr)GetProcAddress(hStorm, MAKEINTRESOURCEA(266));
	CloseArchivePtr pfnClose = (CloseArchivePtr)GetProcAddress(hStorm, MAKEINTRESOURCEA(252));
	HANDLE hMPQ = NULL;
	if (!pfnOpen || !pfnClose || !pfnOpen(lpszArchive, 500, 0, &hMPQ))
		return false;
	return pfnClose(hMPQ) != FALSE;
}

static std::string readError()
{
	const DWORD dwError = GetLastError();
	if (dwError == ERROR_FILE_NOT_FOUND)
		return "(none)";
	if (dwError == ERROR_INSUFFICIENT_BUFFER)
		return "refused";
	if (dwError == ERROR_INVALID_PARAMETER)
		return "invalid";
	return "(error " + std::to_string(dwError) + ")";
}

static void reportOpenMPQs(const char* lpszPrefix)
{
	char szName[MAX_PATH] = "";
	if (!GetEnvironmentVariableA("MPQDRAFT_TEST_OPEN_MPQS", szName, sizeof(szName)))
		return;

	const std::string prefix = lpszPrefix;
	if (!g_lpServer || g_lpServer->cbSize < MPQDRAFTSERVER2_SIZE_V1 || !g_lpServer->GetOpenMPQs || !g_lpServer->ReadMPQFile)
	{
		report((prefix + ".open=unsupported").c_str());
		return;
	}

	DWORD nMPQs = 0;
	if (!g_lpServer->GetOpenMPQs(g_lpServer, NULL, sizeof(MPQDRAFTMPQINFO2), 0, &nMPQs))
	{
		report((prefix + ".open.count=" + readError()).c_str());
		return;
	}
	report((prefix + ".open.count=" + std::to_string(nMPQs)).c_str());

	// Room for one more, in case one opens meanwhile
	std::vector<MPQDRAFTMPQINFO2> mpqs(nMPQs + 1);
	DWORD nWritten = 0;
	if (!g_lpServer->GetOpenMPQs(g_lpServer, &mpqs[0], sizeof(MPQDRAFTMPQINFO2), (DWORD)mpqs.size(), &nWritten))
	{
		report((prefix + ".open=" + readError()).c_str());
		return;
	}

	static const char* const kinds[] = {"(unknown)", "patch", "file", "inmpq", "path"};
	std::string line = prefix + ".open=";
	bool bDistinct = true;
	for (DWORD i = 0; i < nWritten; i++)
	{
		const MPQDRAFTMPQINFO2& mpq = mpqs[i];
		const char* lpszBaseName = strrchr(mpq.szFileName, '\\') ? strrchr(mpq.szFileName, '\\') + 1 : mpq.szFileName;

		char szContents[256];
		DWORD nSize = 0;
		std::string contents;
		if (g_lpServer->ReadMPQFile(g_lpServer, mpq.dwMPQID, szName, szContents, sizeof(szContents) - 1, &nSize))
			contents.assign(szContents, nSize);
		else
			contents = readError();

		line += (i ? "|" : "") + std::string(mpq.dwKind <= 4 ? kinds[mpq.dwKind] : kinds[0]) + ":" + std::to_string(mpq.dwPriority)
			+ ":" + lpszBaseName + ":" + (mpq.dwPatchIndex == MPQDRAFT_NOT_A_PATCH_MPQ ? std::string("-") : std::to_string(mpq.dwPatchIndex))
			+ "=" + contents;

		if (!mpq.dwMPQID)
			bDistinct = false;
		for (DWORD j = 0; j < i; j++)
			bDistinct = bDistinct && mpqs[j].dwMPQID != mpq.dwMPQID;
	}
	report(line.c_str());
	report((prefix + ".open.ids=" + (bDistinct ? "distinct" : "repeated")).c_str());

	if (nWritten)
	{
		DWORD nCount = 0;
		report((prefix + ".open.small=" + (g_lpServer->GetOpenMPQs(g_lpServer, &mpqs[0], sizeof(MPQDRAFTMPQINFO2), nWritten - 1, &nCount)
			? std::string("written") : readError() + ":" + std::to_string(nCount))).c_str());
	}

	char szContents[256];
	DWORD nSize = 0;
	report((prefix + ".open.badid=" + (g_lpServer->ReadMPQFile(g_lpServer, 0, szName, szContents, sizeof(szContents), &nSize)
		? std::string("read") : readError())).c_str());

	if (nWritten)
	{
		nSize = 0;
		report((prefix + ".open.read.size=" + (g_lpServer->ReadMPQFile(g_lpServer, mpqs[0].dwMPQID, szName, NULL, 0, &nSize)
			? std::to_string(nSize) : readError())).c_str());

		char cSmall = 0;
		nSize = 0;
		report((prefix + ".open.read.small=" + (g_lpServer->ReadMPQFile(g_lpServer, mpqs[0].dwMPQID, szName, &cSmall, 1, &nSize)
			? std::string("written") : readError() + ":" + std::to_string(nSize))).c_str());
	}

	// The first MPQ listed when the plugin started, to read from by that ID when the game exits
	static DWORD dwInitFirstID = 0;
	if (prefix == "plugin.init" && nWritten)
		dwInitFirstID = mpqs[0].dwMPQID;
	else if (prefix == "plugin.gameexit" && dwInitFirstID)
	{
		nSize = 0;
		std::string contents;
		if (g_lpServer->ReadMPQFile(g_lpServer, dwInitFirstID, szName, szContents, sizeof(szContents) - 1, &nSize))
			contents.assign(szContents, nSize);
		else
			contents = readError();
		report((prefix + ".open.stale=" + contents).c_str());
	}
}

// The MPQ changes so far, for MPQDRAFT_TEST_MPQ_CHANGES. Only one thread opens MPQs in the dummy game.
static std::string g_mpqChanges;

static void WINAPI onMPQChange2(DWORD dwChange, const MPQDRAFTMPQINFO2* lpMPQ)
{
	crashIfAskedIn("mpq");
	static bool bHookMade = false;
	if (hooks("onmpq") && !bHookMade)
	{
		bHookMade = true;
		makeOpenFileHook();
	}
	if (!isSet("MPQDRAFT_TEST_MPQ_CHANGES"))
		return;

	char szName[MAX_PATH] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_MPQ_CHANGES", szName, sizeof(szName));

	char szContents[256];
	DWORD nSize = 0;
	std::string contents;
	if (g_lpServer && g_lpServer->ReadMPQFile(g_lpServer, lpMPQ->dwMPQID, szName, szContents, sizeof(szContents) - 1, &nSize))
		contents.assign(szContents, nSize);
	else
		contents = readError();

	static const char* const kinds[] = {"(unknown)", "patch", "file", "inmpq", "path"};
	const char* lpszBaseName = strrchr(lpMPQ->szFileName, '\\') ? strrchr(lpMPQ->szFileName, '\\') + 1 : lpMPQ->szFileName;
	g_mpqChanges += std::string(g_mpqChanges.empty() ? "" : "|")
		+ (dwChange == MPQDRAFT_MPQ_OPENED ? "opened" : dwChange == MPQDRAFT_MPQ_CLOSED ? "closed" : "(unknown)")
		+ ":" + (lpMPQ->dwKind <= 4 ? kinds[lpMPQ->dwKind] : kinds[0]) + ":" + std::to_string(lpMPQ->dwPriority) + ":" + lpszBaseName
		+ ":" + (lpMPQ->dwPatchIndex == MPQDRAFT_NOT_A_PATCH_MPQ ? std::string("-") : std::to_string(lpMPQ->dwPatchIndex))
		+ "=" + contents;
	report(("plugin.mpqchanges=" + g_mpqChanges).c_str());
}

// --- Hooks, for MPQDRAFT_TEST_HOOK ---

static bool hooks(const char* lpszWhat)
{
	char szHooks[128] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_HOOK", szHooks, sizeof(szHooks));
	return strstr(szHooks, lpszWhat) != NULL;
}

static std::string ownFileName()
{
	HMODULE hModule = NULL;
	char szPath[MAX_PATH] = "";
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&isSet, &hModule);
	GetModuleFileNameA(hModule, szPath, sizeof(szPath));
	return strrchr(szPath, '\\') ? strrchr(szPath, '\\') + 1 : szPath;
}

typedef BOOL (WINAPI *OpenFileExPtr)(HANDLE, LPCSTR, DWORD, HANDLE*);
typedef void (WINAPI *ExitProcessPtr)(UINT);
typedef HWND (WINAPI *CreateWindowExAPtr)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);

static OpenFileExPtr g_pfnOpenFileEx = NULL;
static ExitProcessPtr g_pfnExitProcess = NULL;
static CreateWindowExAPtr g_pfnCreateWindowExA = NULL;

static BOOL WINAPI hookOpenFileEx(HANDLE hMPQ, LPCSTR lpszName, DWORD dwSearchScope, HANDLE* lphFile)
{
	report(("hook.call=" + ownFileName() + ":" + lpszName).c_str());

	char szRename[128] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_HOOK_RENAME", szRename, sizeof(szRename));
	char* lpszTo = strchr(szRename, '>');
	if (lpszTo)
	{
		*lpszTo++ = '\0';
		if (!strcmp(lpszName, szRename))
			lpszName = lpszTo;
	}
	return g_pfnOpenFileEx(hMPQ, lpszName, dwSearchScope, lphFile);
}

static BOOL WINAPI otherOpenFileExHook(HANDLE hMPQ, LPCSTR lpszName, DWORD dwSearchScope, HANDLE* lphFile)
{
	return g_pfnOpenFileEx(hMPQ, lpszName, dwSearchScope, lphFile);
}

static void WINAPI hookExitProcess(UINT uExitCode)
{
	report("hook.exit=1");
	g_pfnExitProcess(uExitCode);
}

static HWND WINAPI hookCreateWindowExA(DWORD dwExStyle, LPCSTR lpClassName, LPCSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam)
{
	report(("hook.window=" + std::string(lpWindowName ? lpWindowName : "")).c_str());
	return g_pfnCreateWindowExA(dwExStyle, lpClassName, lpWindowName, dwStyle, X, Y, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam);
}

static void makeHook(const char* lpszWhat, LPCSTR lpszModule, LPCSTR lpszFunction, void* lpHook, void** lplpOriginal)
{
	std::string line = "plugin.hook." + std::string(lpszWhat) + "=";
	if (g_lpServer->HookFunction(g_lpServer, lpszModule, lpszFunction, lpHook, lplpOriginal))
		line += "1";
	else
		line += "error " + std::to_string(GetLastError());
	report(line.c_str());
}

static void tryHook(const char* lpszCase, const MPQDRAFTSERVER2* lpServer, LPCSTR lpszModule, LPCSTR lpszFunction, void* lpHook, void** lplpOriginal)
{
	SetLastError(0);
	std::string line = "hook.error." + std::string(lpszCase) + "=";
	if (g_lpServer->HookFunction(lpServer, lpszModule, lpszFunction, lpHook, lplpOriginal))
		line += "hooked";
	else
		line += std::to_string(GetLastError());
	report(line.c_str());
}

static void makeOpenFileHook()
{
	makeHook("openfile", "Storm.dll", MAKEINTRESOURCEA(268), (void*)hookOpenFileEx, (void**)&g_pfnOpenFileEx);
}

static void makeHooks()
{
	if (!isSet("MPQDRAFT_TEST_HOOK"))
		return;
	if (!g_lpServer || g_lpServer->cbSize < MPQDRAFTSERVER2_SIZE_V1 || !g_lpServer->HookFunction)
	{
		report("plugin.hook=unsupported");
		return;
	}

	if (hooks("openfile") && !hooks("onmpq"))
		makeOpenFileHook();
	if (hooks("exit"))
		makeHook("exit", "kernel32.dll", "ExitProcess", (void*)hookExitProcess, (void**)&g_pfnExitProcess);
	if (hooks("window"))
		makeHook("window", "user32.dll", "CreateWindowExA", (void*)hookCreateWindowExA, (void**)&g_pfnCreateWindowExA);
	if (hooks("errors"))
	{
		void* lpOriginal = NULL;
		tryHook("nomodule", g_lpServer, "NoSuchModule.dll", "Sleep", (void*)otherOpenFileExHook, &lpOriginal);
		tryHook("nofunction", g_lpServer, "kernel32.dll", "NoSuchFunction", (void*)otherOpenFileExHook, &lpOriginal);
		tryHook("nohook", g_lpServer, "kernel32.dll", "Sleep", NULL, &lpOriginal);
		tryHook("nooriginal", g_lpServer, "kernel32.dll", "Sleep", (void*)otherOpenFileExHook, NULL);
		tryHook("noserver", NULL, "kernel32.dll", "Sleep", (void*)otherOpenFileExHook, &lpOriginal);
		tryHook("twice", g_lpServer, "Storm.dll", MAKEINTRESOURCEA(268), (void*)otherOpenFileExHook, &lpOriginal);
		tryHook("shared", g_lpServer, "Storm.dll", MAKEINTRESOURCEA(269), (void*)hookOpenFileEx, &lpOriginal);
		report(lpOriginal ? "hook.error.original=set" : "hook.error.original=unset");
	}
}

// --- Interfaces between plugins, for MPQDRAFT_TEST_INTERFACE ---

// What the plugin provides for the others
struct TESTINTERFACE
{
	DWORD cbSize;
	// Writes "<the providing plugin's file name>:v<version>" to lpszText
	void (WINAPI *Describe)(char* lpszText, DWORD nSize);
};

static void WINAPI describeV1(char* lpszText, DWORD nSize)
{
	snprintf(lpszText, nSize, "%s:v1", ownFileName().c_str());
}

static void WINAPI describeV2(char* lpszText, DWORD nSize)
{
	snprintf(lpszText, nSize, "%s:v2", ownFileName().c_str());
}

static TESTINTERFACE g_interfaceV1 = { sizeof(TESTINTERFACE), describeV1 };
static TESTINTERFACE g_interfaceV2 = { sizeof(TESTINTERFACE), describeV2 };

static bool interfaces(const char* lpszWhat)
{
	char szWhat[128] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_INTERFACE", szWhat, sizeof(szWhat));
	return strstr(szWhat, lpszWhat) != NULL;
}

static bool hasInterfaceFunctions()
{
	return g_lpServer && g_lpServer->cbSize >= MPQDRAFTSERVER2_SIZE_V1 && g_lpServer->ProvideInterface && g_lpServer->GetPluginInterface;
}

// What the interface says of itself, or the error if there's none
static std::string describeInterface(const void* lpInterface)
{
	if (!lpInterface)
		return "error " + std::to_string(GetLastError());

	char szText[MAX_PATH + 16] = "";
	((const TESTINTERFACE*)lpInterface)->Describe(szText, sizeof(szText));
	return szText;
}

static void askForInterface(const char* lpszKey)
{
	char szFrom[128] = "", szVersion[16] = "";
	if (!GetEnvironmentVariableA("MPQDRAFT_TEST_INTERFACE_FROM", szFrom, sizeof(szFrom)) || !hasInterfaceFunctions())
		return;
	const DWORD dwVersion = GetEnvironmentVariableA("MPQDRAFT_TEST_INTERFACE_VERSION", szVersion, sizeof(szVersion))
		? (DWORD)strtoul(szVersion, NULL, 10) : 1;

	SetLastError(0);
	const void* lpInterface = g_lpServer->GetPluginInterface(g_lpServer, szFrom, dwVersion);
	report((std::string(lpszKey) + "=" + ownFileName() + ":" + describeInterface(lpInterface)).c_str());
}

static void provideInterface(DWORD dwVersion, TESTINTERFACE* lpInterface)
{
	std::string line = "plugin.interface.provide." + std::to_string(dwVersion) + "=";
	if (g_lpServer->ProvideInterface(g_lpServer, dwVersion, lpInterface))
		line += "1";
	else
		line += "error " + std::to_string(GetLastError());
	report(line.c_str());
}

static void tryProvide(const char* lpszCase, const MPQDRAFTSERVER2* lpServer, DWORD dwVersion, void* lpInterface)
{
	SetLastError(0);
	std::string line = "interface.error." + std::string(lpszCase) + "=";
	if (g_lpServer->ProvideInterface(lpServer, dwVersion, lpInterface))
		line += "worked";
	else
		line += std::to_string(GetLastError());
	report(line.c_str());
}

static void tryGet(const char* lpszCase, const MPQDRAFTSERVER2* lpServer, LPCSTR lpszPluginID)
{
	SetLastError(0);
	std::string line = "interface.error." + std::string(lpszCase) + "=";
	if (g_lpServer->GetPluginInterface(lpServer, lpszPluginID, 1))
		line += "worked";
	else
		line += std::to_string(GetLastError());
	report(line.c_str());
}

static void useInterfaces()
{
	if (!isSet("MPQDRAFT_TEST_INTERFACE") && !isSet("MPQDRAFT_TEST_INTERFACE_FROM"))
		return;
	if (!hasInterfaceFunctions())
	{
		report("plugin.interface=unsupported");
		return;
	}

	if (interfaces("provide"))
	{
		provideInterface(1, &g_interfaceV1);
		provideInterface(2, &g_interfaceV2);
	}
	askForInterface("interface.init");

	if (interfaces("errors"))
	{
		const std::string ownID = g_lpServer->nPlugins ? g_lpServer->lpPlugins[0].lpszID : "";
		tryProvide("twice", g_lpServer, 1, &g_interfaceV2);
		report(("interface.error.twice.kept=" + describeInterface(g_lpServer->GetPluginInterface(g_lpServer, ownID.c_str(), 1))).c_str());
		tryProvide("nointerface", g_lpServer, 3, NULL);
		tryProvide("noserver", NULL, 3, &g_interfaceV1);
		tryGet("getnoserver", NULL, ownID.c_str());
		tryGet("getnoid", g_lpServer, NULL);

		DWORD nProvided = 0;
		SetLastError(0);
		while (nProvided < 1000 && g_lpServer->ProvideInterface(g_lpServer, 1000 + nProvided, &g_interfaceV1))
			nProvided++;
		report(("interface.error.full=" + std::to_string(nProvided) + ":" + std::to_string(GetLastError())).c_str());
	}
}

static void WINAPI onGameWindow2(HWND hWnd)
{
	crashIfAskedIn("window");
	char szTitle[64] = "";
	GetWindowTextA(hWnd, szTitle, sizeof(szTitle));
	report(("plugin.window=" + std::string(szTitle) + (IsWindowVisible(hWnd) ? ":visible" : ":hidden")).c_str());
	report(GetCurrentThreadId() == g_dwInitThreadID ? "plugin.window.thread=main" : "plugin.window.thread=other");

	DWORD nMPQs = 0;
	report(("plugin.window.mpqs=" + (g_lpServer && g_lpServer->GetOpenMPQs(g_lpServer, NULL, sizeof(MPQDRAFTMPQINFO2), 0, &nMPQs)
		? std::to_string(nMPQs) : readError())).c_str());
}

static void WINAPI onGameExit2()
{
	crashIfAskedIn("exit");
	report("plugin.gameexit=1");
	char szArchive[MAX_PATH] = "";
	if (GetEnvironmentVariableA("MPQDRAFT_TEST_EXIT_ARCHIVE", szArchive, sizeof(szArchive)))
		report(openAndCloseThroughStorm(szArchive) ? "plugin.gameexit.archive=1" : "plugin.gameexit.archive=0");
	askForInterface("interface.exit");
	reportOpenMPQs("plugin.gameexit");
	if (isSet("MPQDRAFT_TEST_REPORTS") && g_lpServer && g_lpServer->Report)
		g_lpServer->Report(g_lpServer, MPQDRAFT_REPORT_INFO, "Exiting");

	char szContents[256];
	readThroughStorm("patch.txt", szContents, sizeof(szContents));
	char szLine[300];
	snprintf(szLine, sizeof(szLine), "plugin.gameexit.read=%s", szContents);
	report(szLine);
}

// Reports what it's told, joining lists with '|', and reports an error or a
// warning to MPQDraft if asked to
static void WINAPI checkReady2(const MPQDRAFTREADINESS2* lpContext)
{
	std::string line = "ready.game=" + std::string(lpContext->lpszGame);
	report(line.c_str());
	line = "ready.target=" + std::string(lpContext->lpszTargetPath);
	report(line.c_str());
	line = "ready.version=" + std::string(lpContext->lpszGameVersion);
	report(line.c_str());
	line = "ready.flags=" + std::to_string(lpContext->dwFlags);
	report(line.c_str());

	line = "ready.mpqs=";
	for (DWORD i = 0; i < lpContext->nMPQs; i++)
		line += (i ? "|" : "") + std::string(lpContext->lplpszMPQs[i]);
	report(line.c_str());

	line = "ready.plugins=";
	for (DWORD i = 0; i < lpContext->nPlugins; i++)
	{
		const MPQDRAFTPLUGININFO2* lpInfo = (const MPQDRAFTPLUGININFO2*)((const BYTE*)lpContext->lpPlugins + i * lpContext->cbPluginInfo);
		line += (i ? "|" : "") + std::string(lpInfo->lpszID) + ":" + lpInfo->lpszName + ":" + lpInfo->lpszVersion;
	}
	report(line.c_str());

	if (lpContext->cbSize >= MPQDRAFTREADINESS2_SIZE_V1)
	{
		line = "ready.settings=";
		for (DWORD i = 0; i < lpContext->nSettings; i++)
		{
			const MPQDRAFTSETTING2* lpSetting = (const MPQDRAFTSETTING2*)((const BYTE*)lpContext->lpSettings + i * lpContext->cbSetting);
			line += (i ? "|" : "") + std::string(lpSetting->lpszName) + "=" + lpSetting->lpszValue;
		}
		report(line.c_str());
	}

	if (isSet("MPQDRAFT_TEST_NOT_READY"))
		lpContext->Report(lpContext, MPQDRAFT_REPORT_ERROR, "No file chosen");
	if (isSet("MPQDRAFT_TEST_WARN"))
	{
		lpContext->Report(lpContext, MPQDRAFT_REPORT_WARNING, "Untested game version");
		lpContext->Report(lpContext, MPQDRAFT_REPORT_WARNING, "Caf\xC3\xA9");
	}
	if (isSet("MPQDRAFT_TEST_LONG_WARNING"))
		lpContext->Report(lpContext, MPQDRAFT_REPORT_WARNING, (std::string(4095, 'a') + "\xC3\xA9" "b").c_str());
}

static const char* fileNameOf(const char* lpszPath)
{
	return strrchr(lpszPath, '\\') ? strrchr(lpszPath, '\\') + 1 : lpszPath;
}

static BOOL WINAPI prepareGame2(const MPQDRAFTLAUNCH2* lpLaunch)
{
	if (!lpLaunch || lpLaunch->cbSize < MPQDRAFTLAUNCH2_SIZE_V1)
	{
		report("launch.game=unsupported");
		return TRUE;
	}

	report(("launch.pid=" + std::to_string(GetCurrentProcessId())).c_str());
	report(("launch.thread=" + std::to_string(GetCurrentThreadId())).c_str());
	report(!g_lpHost ? "launch.where=none" : g_lpHost->dwWhere == MPQDRAFT_HOST_SETUP ? "launch.where=setup"
		: g_lpHost->dwWhere == MPQDRAFT_HOST_GAME ? "launch.where=game" : "launch.where=unknown");
	report(("launch.language=" + std::string(g_lpHost ? g_lpHost->szLanguage : "")).c_str());
	report(("launch.game=" + std::string(lpLaunch->lpszGame)).c_str());
	report(("launch.target=" + std::string(fileNameOf(lpLaunch->lpszTargetPath))).c_str());
	report(("launch.version=" + std::string(lpLaunch->lpszGameVersion)).c_str());

	std::string line = "launch.mpqs=";
	for (DWORD i = 0; i < lpLaunch->nMPQs; i++)
		line += (i ? "|" : "") + std::string(fileNameOf(lpLaunch->lplpszMPQs[i]));
	report(line.c_str());

	line = "launch.plugins=";
	for (DWORD i = 0; i < lpLaunch->nPlugins; i++)
	{
		const MPQDRAFTPLUGININFO2* lpInfo = (const MPQDRAFTPLUGININFO2*)((const BYTE*)lpLaunch->lpPlugins + i * lpLaunch->cbPluginInfo);
		line += (i ? "|" : "") + std::string(lpInfo->lpszID) + ":" + lpInfo->lpszName + ":" + lpInfo->lpszVersion;
	}
	report(line.c_str());

	line = "launch.settings=";
	for (DWORD i = 0; i < lpLaunch->nSettings; i++)
	{
		const MPQDRAFTSETTING2* lpSetting = (const MPQDRAFTSETTING2*)((const BYTE*)lpLaunch->lpSettings + i * lpLaunch->cbSetting);
		std::string value = lpSetting->lpszValue;
		if (!strcmp(lpSetting->lpszName, "mod_file") && !value.empty())
		{
			FILE* pFile = fopen(value.c_str(), "rb");
			char szContents[256] = "";
			const size_t nRead = pFile ? fread(szContents, 1, sizeof(szContents) - 1, pFile) : 0;
			if (pFile)
				fclose(pFile);
			value = pFile ? std::string(szContents, nRead) : "(missing " + value + ")";
		}
		line += (i ? "|" : "") + std::string(lpSetting->lpszName) + "=" + value;
	}
	report(line.c_str());

	char szModule[MPQDRAFT_MAX_PATH_UTF8] = "", szSmall[8] = "";
	if (lpLaunch->GetPluginModule(lpLaunch, 0, szModule, sizeof(szModule)) && !lpLaunch->GetPluginModule(lpLaunch, 0, szSmall, sizeof(szSmall))
		&& !lpLaunch->GetPluginModule(lpLaunch, 12345, szSmall, sizeof(szSmall)))
		report(("launch.ownmodule.file=" + std::string(fileNameOf(szModule))).c_str());
	else
		report("launch.ownmodule.file=(wrong)");

	char szFile[MAX_PATH] = "";
	if (GetEnvironmentVariableA("MPQDRAFT_TEST_PREPARE_FILE", szFile, sizeof(szFile)))
	{
		FILE* pFile = fopen(szFile, "wb");
		if (pFile)
		{
			fputs("prepared", pFile);
			fclose(pFile);
		}
	}

	char szWhat[32] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_PREPARE", szWhat, sizeof(szWhat));
	if (!strcmp(szWhat, "warn"))
		lpLaunch->Report(lpLaunch, MPQDRAFT_REPORT_WARNING, "Barely prepared");
	if (!strcmp(szWhat, "fail"))
		lpLaunch->Report(lpLaunch, MPQDRAFT_REPORT_ERROR, "Not prepared");
	return strcmp(szWhat, "fail") && strcmp(szWhat, "silentfail");
}

// Whether CanPatchExecutable was the last to fail
static bool g_bRefusedProgram = false;

static BOOL WINAPI getErrorMessage2(LPSTR lpszMessage, DWORD nBufferSize)
{
	snprintf(lpszMessage, nBufferSize, g_bRefusedProgram ? "Wrong game version" : "No file chosen");
	return TRUE;
}

// The optional functions are left out, to check that MPQDraft copes
static MPQDRAFTPLUGIN2 g_plugin2 = {
	sizeof(MPQDRAFTPLUGIN2),
	NULL,	// CanPatchExecutable
	NULL,	// CheckReady
	getModules2,
	initializePlugin2,
	NULL,	// OnGameExit
	getErrorMessage2,
	NULL,	// OnMPQChange
	NULL,	// OnGameWindow
	NULL,	// PrepareGame
};

static BOOL WINAPI cantPatch2(LPCSTR lpszEXEFileName)
{
	report(("canpatch.program=" + std::string(lpszEXEFileName ? fileNameOf(lpszEXEFileName) : "(null)")).c_str());
	report(("canpatch.pid=" + std::to_string(GetCurrentProcessId())).c_str());

	char szWhat[32] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_CANT_PATCH", szWhat, sizeof(szWhat));
	g_bRefusedProgram = strcmp(szWhat, "ask") != 0;
	return !g_bRefusedProgram;
}

extern "C" BOOL WINAPI TestPlugin2Entry(const MPQDRAFTHOST2* lpHost, const MPQDRAFTPLUGIN2** lppMPQDraftPlugin)
{
	// Only in the game, as MPQDraft doesn't catch crashes elsewhere
	if (lpHost && lpHost->dwWhere == MPQDRAFT_HOST_GAME)
		crashIfAskedIn("entry");
	if (lpHost && lpHost->cbSize >= MPQDRAFTHOST2_SIZE_V1)
	{
		char szLine[64];
		sprintf(szLine, "host.version=%lu", (unsigned long)lpHost->dwVersion);
		report(szLine);
		snprintf(szLine, sizeof(szLine), "host.language=%s", lpHost->szLanguage);
		report(szLine);
		g_lpHost = lpHost;
		report(lpHost->dwWhere == MPQDRAFT_HOST_SETUP ? "host.where=setup"
			: lpHost->dwWhere == MPQDRAFT_HOST_GAME ? "host.where=game" : "host.where=unknown");
	}

	char szSize[32] = "";
	if (GetEnvironmentVariableA("MPQDRAFT_TEST_STRUCT_SIZE", szSize, sizeof(szSize)))
		g_plugin2.cbSize = (DWORD)strtoul(szSize, NULL, 10);
	else
		g_plugin2.cbSize = sizeof(MPQDRAFTPLUGIN2);
	g_plugin2.InitializePlugin = isSet("MPQDRAFT_TEST_NO_INIT") ? NULL : initializePlugin2;
	g_plugin2.CheckReady = isSet("MPQDRAFT_TEST_NO_CHECK") ? NULL : checkReady2;
	g_plugin2.CanPatchExecutable = isSet("MPQDRAFT_TEST_CANT_PATCH") ? cantPatch2 : NULL;
	g_plugin2.GetErrorMessage = isSet("MPQDRAFT_TEST_NO_MESSAGE") ? NULL : getErrorMessage2;
	g_plugin2.OnGameExit = isSet("MPQDRAFT_TEST_ON_EXIT") || crashesIn("exit") || isSet("MPQDRAFT_TEST_INTERFACE_FROM") ? onGameExit2 : NULL;
	g_plugin2.OnMPQChange = isSet("MPQDRAFT_TEST_MPQ_CHANGES") || crashesIn("mpq") || hooks("onmpq") ? onMPQChange2 : NULL;
	g_plugin2.OnGameWindow = isSet("MPQDRAFT_TEST_WINDOW") || crashesIn("window") ? onGameWindow2 : NULL;
	g_plugin2.PrepareGame = isSet("MPQDRAFT_TEST_PREPARE") ? prepareGame2 : NULL;

	if (isSet("MPQDRAFT_TEST_GUARDED"))
	{
		// Two pages, of which the second can't be read
		SYSTEM_INFO info;
		GetSystemInfo(&info);
		BYTE* pPages = (BYTE*)VirtualAlloc(NULL, info.dwPageSize * 2, MEM_COMMIT, PAGE_READWRITE);
		DWORD dwOldProtect;
		VirtualProtect(pPages + info.dwPageSize, info.dwPageSize, PAGE_NOACCESS, &dwOldProtect);

		MPQDRAFTPLUGIN2* pGuarded = (MPQDRAFTPLUGIN2*)(pPages + info.dwPageSize - MPQDRAFTPLUGIN2_SIZE_V1);
		memcpy(pGuarded, &g_plugin2, MPQDRAFTPLUGIN2_SIZE_V1);
		pGuarded->cbSize = MPQDRAFTPLUGIN2_SIZE_V1;
		*lppMPQDraftPlugin = pGuarded;
		return TRUE;
	}

	*lppMPQDraftPlugin = &g_plugin2;
	return TRUE;
}
