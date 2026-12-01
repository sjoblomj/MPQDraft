/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testplugin_common.cpp : What every test plugin has; see testplugin.h.
//
// MPQDRAFT_TEST_MODULES says how many modules GetModules reports when asked for
// the count, and how many it then returns, as "count,returned". Without it, the
// plugin has no modules. MPQDRAFT_TEST_MODULES_THREAD makes either plugin
// report the thread each call of GetModules comes on, as
// "modules.thread=<thread ID>".
//
// MPQDRAFT_TEST_TEXT puts a non-English letter in the names and module file
// names: "latin" for an e with an acute accent, and "cyrillic" for the letter
// zhe. The old-style plugin uses code page 1252, which only has the first, and
// the new-style plugin UTF-8.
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
// When it's initialized in a game, either plugin:
//   - reports "plugin.initialized=1"
//   - with MPQDRAFT_TEST_INIT_WINDOW, shows a window of its own, reporting
//     "plugin.init.window=1" if it's visible
//   - with MPQDRAFT_TEST_INIT_READ, reads patch.txt through Storm, and reports
//     "plugin.init.read=<contents>", or "(none)" if it can't
//   - with MPQDRAFT_TEST_INIT_ARCHIVE, opens the archive it names through
//     Storm, and closes it again, reporting "plugin.init.archive=1" if both
//     worked
//   - with MPQDRAFT_TEST_ABORT, fails
//
// Either plugin reports "plugin.loaded=1" whenever its DLL is loaded to run.
// MPQDRAFT_TEST_FAIL_ATTACH makes DllMain fail, so the DLL isn't loaded at all.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tests/testplugin.h"
#include "common/FunctionCast.h"

bool isSet(const char* lpszName)
{
	return GetEnvironmentVariableA(lpszName, NULL, 0) != 0;
}

void report(const char* lpszLine)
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

const char* fileNameOf(const char* lpszPath)
{
	return strrchr(lpszPath, '\\') ? strrchr(lpszPath, '\\') + 1 : lpszPath;
}

std::string ownFileName()
{
	HMODULE hModule = NULL;
	char szPath[MAX_PATH] = "";
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&isSet, &hModule);
	GetModuleFileNameA(hModule, szPath, sizeof(szPath));
	return fileNameOf(szPath);
}

bool crashesIn(const char* lpszCall)
{
	char szCall[32] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_CRASH", szCall, sizeof(szCall));
	if (strcmp(szCall, lpszCall))
		return false;

	// Only in the copy of the plugin with that file name
	char szOnly[MAX_PATH] = "";
	if (!GetEnvironmentVariableA("MPQDRAFT_TEST_CRASH_ONLY", szOnly, sizeof(szOnly)))
		return true;
	return !_stricmp(ownFileName().c_str(), szOnly);
}

void crashIfAskedIn(const char* lpszCall)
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

void getModuleCounts(DWORD& count, DWORD& returned)
{
	char szValue[64] = "";
	unsigned long first = 0, second = 0;
	if (GetEnvironmentVariableA("MPQDRAFT_TEST_MODULES", szValue, sizeof(szValue)))
		sscanf(szValue, "%lu,%lu", &first, &second);
	count = first;
	returned = second;
}

const char* testLetter(bool bUtf8)
{
	char szValue[16] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_TEXT", szValue, sizeof(szValue));
	if (!strcmp(szValue, "latin"))
		return bUtf8 ? "\xC3\xA9" : "\xE9";
	if (!strcmp(szValue, "cyrillic") && bUtf8)
		return "\xD0\x96";
	return "";
}

void reportModulesThread()
{
	if (isSet("MPQDRAFT_TEST_MODULES_THREAD"))
		report(("modules.thread=" + std::to_string(GetCurrentThreadId())).c_str());
}

// Reads a file through Storm the way a game would, from whichever archive Storm
// chooses. Storm's functions are only exported by ordinal.
void readThroughStorm(const char* lpszName, char* lpszContents, DWORD nSize)
{
	typedef BOOL (WINAPI *OpenFileExPtr)(HANDLE, LPCSTR, DWORD, HANDLE*);
	typedef BOOL (WINAPI *ReadFilePtr)(HANDLE, LPVOID, DWORD, LPDWORD, LPVOID);
	typedef BOOL (WINAPI *CloseFilePtr)(HANDLE);

	strcpy(lpszContents, "(none)");
	HMODULE hStorm = GetModuleHandleA("Storm.dll");
	if (!hStorm)
		return;

	OpenFileExPtr pfnOpen = FunctionCast<OpenFileExPtr>(GetProcAddress(hStorm, MAKEINTRESOURCEA(268)));
	ReadFilePtr pfnRead = FunctionCast<ReadFilePtr>(GetProcAddress(hStorm, MAKEINTRESOURCEA(269)));
	CloseFilePtr pfnClose = FunctionCast<CloseFilePtr>(GetProcAddress(hStorm, MAKEINTRESOURCEA(253)));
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
bool openAndCloseThroughStorm(const char* lpszArchive)
{
	typedef BOOL (WINAPI *OpenArchivePtr)(LPCSTR, DWORD, DWORD, HANDLE*);
	typedef BOOL (WINAPI *CloseArchivePtr)(HANDLE);

	HMODULE hStorm = GetModuleHandleA("Storm.dll");
	if (!hStorm)
		return false;

	OpenArchivePtr pfnOpen = FunctionCast<OpenArchivePtr>(GetProcAddress(hStorm, MAKEINTRESOURCEA(266)));
	CloseArchivePtr pfnClose = FunctionCast<CloseArchivePtr>(GetProcAddress(hStorm, MAKEINTRESOURCEA(252)));
	HANDLE hMPQ = NULL;
	if (!pfnOpen || !pfnClose || !pfnOpen(lpszArchive, 500, 0, &hMPQ))
		return false;
	return pfnClose(hMPQ) != FALSE;
}

DWORD g_dwInitThreadID = 0;

BOOL initialize()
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
	{
		if (isSet("MPQDRAFT_TEST_FAIL_ATTACH"))
			return FALSE;
		report("plugin.loaded=1");
	}
	else if (dwReason == DLL_PROCESS_DETACH && !lpReserved)
		report("plugin.unloaded=1");
	return TRUE;
}
