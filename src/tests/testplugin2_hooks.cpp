/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testplugin2_hooks.cpp : Hooks the new-style test plugins make through their
// server in the game; see testplugin.h.
//
// MPQDRAFT_TEST_HOOK makes the plugin hook functions through its server when
// it's initialized in a game. It's a list of what to hook:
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

#include <string.h>
#include "tests/testplugin.h"
#include "common/FunctionCast.h"

bool hooks(const char* lpszWhat)
{
	char szHooks[128] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_HOOK", szHooks, sizeof(szHooks));
	return strstr(szHooks, lpszWhat) != NULL;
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

static void makeHook(const char* lpszWhat, LPCSTR lpszModule, LPCSTR lpszFunction, FARPROC lpHook, FARPROC* lplpOriginal)
{
	std::string line = "plugin.hook." + std::string(lpszWhat) + "=";
	if (g_lpServer->HookFunction(g_lpServer, lpszModule, lpszFunction, lpHook, lplpOriginal))
		line += "1";
	else
		line += "error " + std::to_string(GetLastError());
	report(line.c_str());
}

static void tryHook(const char* lpszCase, const MPQDRAFTSERVER2* lpServer, LPCSTR lpszModule, LPCSTR lpszFunction, FARPROC lpHook, FARPROC* lplpOriginal)
{
	SetLastError(0);
	std::string line = "hook.error." + std::string(lpszCase) + "=";
	if (g_lpServer->HookFunction(lpServer, lpszModule, lpszFunction, lpHook, lplpOriginal))
		line += "hooked";
	else
		line += std::to_string(GetLastError());
	report(line.c_str());
}

void makeOpenFileHook()
{
	makeHook("openfile", "Storm.dll", MAKEINTRESOURCEA(268), FunctionCast<FARPROC>(hookOpenFileEx), (FARPROC*)&g_pfnOpenFileEx);
}

void makeHooks()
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
		makeHook("exit", "kernel32.dll", "ExitProcess", FunctionCast<FARPROC>(hookExitProcess), (FARPROC*)&g_pfnExitProcess);
	if (hooks("window"))
		makeHook("window", "user32.dll", "CreateWindowExA", FunctionCast<FARPROC>(hookCreateWindowExA), (FARPROC*)&g_pfnCreateWindowExA);
	if (hooks("errors"))
	{
		FARPROC lpOriginal = NULL;
		tryHook("nomodule", g_lpServer, "NoSuchModule.dll", "Sleep", FunctionCast<FARPROC>(otherOpenFileExHook), &lpOriginal);
		tryHook("nofunction", g_lpServer, "kernel32.dll", "NoSuchFunction", FunctionCast<FARPROC>(otherOpenFileExHook), &lpOriginal);
		tryHook("nohook", g_lpServer, "kernel32.dll", "Sleep", NULL, &lpOriginal);
		tryHook("nooriginal", g_lpServer, "kernel32.dll", "Sleep", FunctionCast<FARPROC>(otherOpenFileExHook), NULL);
		tryHook("noserver", NULL, "kernel32.dll", "Sleep", FunctionCast<FARPROC>(otherOpenFileExHook), &lpOriginal);
		tryHook("twice", g_lpServer, "Storm.dll", MAKEINTRESOURCEA(268), FunctionCast<FARPROC>(otherOpenFileExHook), &lpOriginal);
		tryHook("shared", g_lpServer, "Storm.dll", MAKEINTRESOURCEA(269), FunctionCast<FARPROC>(hookOpenFileEx), &lpOriginal);
		report(lpOriginal ? "hook.error.original=set" : "hook.error.original=unset");
	}
}
