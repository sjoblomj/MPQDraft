/*
	SPDX-License-Identifier: MIT OR CDDL-1.0
	Copyright (c) 2026 Johan Sjöblom

	This file is licensed under the MIT License or the Common Development and
	Distribution License Version 1.0, as you choose. See LICENSE.md beside it.
*/

/*
	sampleplugin.c : A sample MPQDraft plugin, to start your own from.

	It reports which files the game opens from its MPQs, back to MPQDraft,
	which shows the reports when started from the command line. On the way
	it shows the parts most plugins need:
	  - The entry point, GetMPQDraftPlugin2, and the plugin's functions
	  - Checking what the plugin is used with, before the game starts
	  - Reading the plugin's settings, which sampleplugin.ini declares
	  - Replacing a function the game calls, here one of Storm's
	  - Being told when MPQs open and close, and when the game exits
	  - Reporting errors, warnings and information

	It's plain C, and uses nothing but Windows itself, so it builds with any
	compiler that makes 32-bit Windows DLLs. See README.md for how to build
	and try it, and MPQDraftPlugin.h for everything a plugin can do.
*/

#include <windows.h>
#include "MPQDraftPlugin.h"

/* Storm's SFileOpenFileEx, which Blizzard's games open files in MPQs with. It's exported by number only. */
#define STORM_SFILEOPENFILEEX MAKEINTRESOURCEA(268)
typedef BOOL (WINAPI *SFileOpenFileExPtr)(HANDLE hMPQ, LPCSTR lpszFileName, DWORD dwSearchScope, HANDLE *lphFile);

/* What MPQDraft gave the plugin in the game, which stays valid for as long as the game runs */
static const MPQDRAFTSERVER2 *Server = NULL;

/*
	The settings, read once in InitializePlugin and never changed after, as
	the hook runs on any of the game's threads. The filter is kept as UTF-16,
	Windows' own text, as it has to be compared with the game's file names.
*/
static WCHAR Filter[256] = L"";
static BOOL LogMPQs = TRUE;
static LONG Limit = 100;	/* 0 for no limit */

/* Changed from several threads at once, so only with the Interlocked functions */
static LONG FilesAsked = 0, FilesLogged = 0;

/* What the hook calls to carry on: the next plugin's hook, MPQDraft's own, or Storm's function */
static SFileOpenFileExPtr NextOpenFileEx = NULL;

/* Whether text contains part, whatever the case of its letters */
static BOOL Contains(LPCWSTR lpszText, LPCWSTR lpszPart)
{
	const int nPart = lstrlenW(lpszPart);
	for (; *lpszText; lpszText++)
	{
		if (CompareStringW(LOCALE_INVARIANT, NORM_IGNORECASE, lpszText, min(nPart, lstrlenW(lpszText)), lpszPart, nPart) == CSTR_EQUAL)
			return TRUE;
	}
	return nPart == 0;
}

/* Reports "<what>: <name>" to MPQDraft, with the name in UTF-8. wsprintfA never writes more than 1024 characters. */
static void ReportNamed(DWORD dwSeverity, LPCSTR lpszWhat, LPCSTR lpszName)
{
	char szMessage[1025];
	wsprintfA(szMessage, "%s: %s", lpszWhat, lpszName);
	Server->Report(Server, dwSeverity, szMessage);
}

/*
	The game's calls to SFileOpenFileEx come here instead, on whichever thread
	the game makes them, and several at a time. A hook has to behave as the
	function it replaces, so this one passes every call on, and gives back
	the result and the error code unchanged.
*/
static BOOL WINAPI OpenFileExHook(HANDLE hMPQ, LPCSTR lpszFileName, DWORD dwSearchScope, HANDLE *lphFile)
{
	const BOOL bOpened = NextOpenFileEx(hMPQ, lpszFileName, dwSearchScope, lphFile);
	const DWORD dwError = GetLastError();

	/*
		Text needs care in a plugin. The game names its files in the system's
		code page, as Windows' "A" functions do, while MPQDraft gives the
		plugin its settings, and takes its reports, in UTF-8. On Korean or
		Chinese Windows, the two differ for every letter beyond English ones,
		so the name is converted, by way of UTF-16, before it's compared or
		reported.
	*/
	WCHAR szName[MAX_PATH];
	char szUtf8Name[MAX_PATH * 3];

	InterlockedIncrement(&FilesAsked);
	if (lpszFileName && MultiByteToWideChar(CP_ACP, 0, lpszFileName, -1, szName, MAX_PATH) && Contains(szName, Filter)
		&& WideCharToMultiByte(CP_UTF8, 0, szName, -1, szUtf8Name, sizeof(szUtf8Name), NULL, NULL))
	{
		const LONG nLogged = InterlockedIncrement(&FilesLogged);
		if (!Limit || nLogged <= Limit)
			ReportNamed(MPQDRAFT_REPORT_INFO, bOpened ? "Opened" : "Not found", szUtf8Name);
		if (Limit && nLogged == Limit)
			Server->Report(Server, MPQDRAFT_REPORT_WARNING, "That was the last file logged, as the limit set for the plugin was reached");
	}

	SetLastError(dwError);
	return bOpened;
}

/*
	Called in MPQDraft itself, when the user is about to start the game or
	make a SEMPQ, to check that the plugin can be used with what's chosen.
	An error stops the user from going on, and a warning lets them choose.
	Optional: a plugin with nothing to check leaves it out.
*/
static void WINAPI CheckReady(const MPQDRAFTREADINESS2 *lpContext)
{
	if (!lpContext->lpszGame[0])
		lpContext->Report(lpContext, MPQDRAFT_REPORT_WARNING, "MPQDraft doesn't know this game, so it may not read its files with Storm. Nothing is logged for a game that doesn't.");
}

/* The value of one of the plugin's settings, by the name sampleplugin.ini gives it, or "" if there's none */
static LPCSTR GetSetting(LPCSTR lpszName)
{
	DWORD i;
	for (i = 0; i < Server->nSettings; i++)
	{
		/* Later versions of MPQDraft may have larger entries, so the size comes from the server */
		const MPQDRAFTSETTING2 *lpSetting = (const MPQDRAFTSETTING2 *)((const BYTE *)Server->lpSettings + i * Server->cbSetting);
		if (!lstrcmpA(lpSetting->lpszName, lpszName))
			return lpSetting->lpszValue;
	}
	return "";
}

/*
	Called in the game, on its main thread, before any of the game's own code
	has run. The game can't start until this returns. Returning FALSE stops
	the game, after reporting an error that says why.
*/
static BOOL WINAPI InitializePlugin(const MPQDRAFTSERVER2 *lpMPQDraftServer)
{
	LPCSTR lpszLimit;

	/* A version of MPQDraft older than the plugin was built for would have a smaller server. This plugin only uses the first version's. */
	if (!lpMPQDraftServer || lpMPQDraftServer->cbSize < MPQDRAFTSERVER2_SIZE_V1)
		return FALSE;
	Server = lpMPQDraftServer;

	/* Text settings are UTF-8, bool settings "1" or "0", and choice settings the name of the choice */
	if (!MultiByteToWideChar(CP_UTF8, 0, GetSetting("filter"), -1, Filter, sizeof(Filter) / sizeof(Filter[0])))
		Filter[0] = L'\0';
	LogMPQs = lstrcmpA(GetSetting("log_mpqs"), "0") != 0;
	lpszLimit = GetSetting("limit");
	Limit = !lstrcmpA(lpszLimit, "all") ? 0 : !lstrcmpA(lpszLimit, "thousand") ? 1000 : 100;

	/*
		MPQDraft does the hooking, so that this hook works together with
		MPQDraft's own and other plugins'. Passing a call on from the hook
		still reaches the mod's MPQs. A game without Storm isn't an error
		for this plugin, only something to tell its user. The hook is cast
		through void (*)(void), which GCC takes as any function, as it
		otherwise warns of casting one function type to another.
	*/
	if (Server->HookFunction(Server, "Storm.dll", STORM_SFILEOPENFILEEX, (FARPROC)(void (*)(void))OpenFileExHook, (FARPROC *)&NextOpenFileEx))
		ReportNamed(MPQDRAFT_REPORT_INFO, "Logging the files the game opens, in", Server->lpszTargetPath);
	else if (GetLastError() == ERROR_MOD_NOT_FOUND)
		Server->Report(Server, MPQDRAFT_REPORT_WARNING, "The game doesn't use Storm, so there are no files to log");
	else
	{
		Server->Report(Server, MPQDRAFT_REPORT_ERROR, "Storm's function for opening files could not be replaced");
		return FALSE;
	}
	return TRUE;
}

/*
	Called in the game each time an MPQ opens or closes, on the thread that
	did it, which waits for this to return. Optional. It's also told before
	an MPQ closes, which this plugin has no use for.
*/
static void WINAPI OnMPQChange(DWORD dwChange, const MPQDRAFTMPQINFO2 *lpMPQ)
{
	if (LogMPQs && dwChange != MPQDRAFT_MPQ_CLOSING)
		ReportNamed(MPQDRAFT_REPORT_INFO, dwChange == MPQDRAFT_MPQ_OPENED ? "MPQ opened" : "MPQ closed", lpMPQ->szFileName);
}

/*
	Called in the game when it exits normally, but not if it crashes. The
	hook may still be called during and after this, so nothing it uses is
	freed. Optional.
*/
static void WINAPI OnGameExit(void)
{
	char szMessage[128];
	wsprintfA(szMessage, "The game asked for %ld files, of which %ld matched", FilesAsked, FilesLogged);
	Server->Report(Server, MPQDRAFT_REPORT_INFO, szMessage);
}

/* The plugin's functions. It has to stay valid for as long as the plugin is loaded, so it's a global. */
static MPQDRAFTPLUGIN2 Plugin;

/*
	The entry point, which MPQDraft finds by name. It's called first, both
	in MPQDraft itself and in the game, and lpHost->dwWhere tells which. It
	should do nothing but hand over the plugin's functions: MPQDraft may
	load the plugin just to look at them.
*/
__declspec(dllexport) BOOL WINAPI GetMPQDraftPlugin2(const MPQDRAFTHOST2 *lpHost, const MPQDRAFTPLUGIN2 **lppMPQDraftPlugin)
{
	if (!lpHost || lpHost->cbSize < MPQDRAFTHOST2_SIZE_V1 || !lppMPQDraftPlugin)
		return FALSE;

	/* Functions left as NULL are ones the plugin doesn't have. Only InitializePlugin is required. */
	ZeroMemory(&Plugin, sizeof(Plugin));
	Plugin.cbSize = sizeof(Plugin);
	Plugin.CheckReady = CheckReady;
	Plugin.InitializePlugin = InitializePlugin;
	Plugin.OnMPQChange = OnMPQChange;
	Plugin.OnGameExit = OnGameExit;

	*lppMPQDraftPlugin = &Plugin;
	return TRUE;
}
