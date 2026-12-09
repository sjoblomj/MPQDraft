/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testplugin2.cpp : The new-style test plugins, exporting only
// GetMPQDraftPlugin2, outside the game; see testplugin.h. TestPlugin2.dll is
// named "Test plugin 2" in its description (testplugin2.ini), and the others
// have other descriptions or none; see CMakeLists.txt.
//
// The plugin reports the host it got from GetMPQDraftPlugin2, as
// "host.version=<version>", "host.language=<language>" and "host.where=setup"
// or "host.where=game", both in the wizards and in the game.
//
// MPQDRAFT_TEST_STRUCT_SIZE sets the plugin's cbSize, and
// MPQDRAFT_TEST_NO_INIT leaves out its InitializePlugin, which isn't optional.
// MPQDRAFT_TEST_GUARDED puts its structure at the very end of its memory, with
// only its first-version size, so MPQDraft crashes if it reads past what the
// plugin says it has.
//
// It has as many modules as the first number in MPQDRAFT_TEST_MODULES, and
// keeps to the capacity it's given. MPQDRAFT_TEST_FIRST_MODULE_ID gives its
// first module that ID, as a number in C's notation, such as 0xFFFF0000.
// MPQDRAFT_TEST_UNTERMINATED, MPQDRAFT_TEST_MODULE_ID_ZERO,
// MPQDRAFT_TEST_SAME_MODULE_IDS and MPQDRAFT_TEST_SAME_MODULE_FILES do as for
// the old-style plugin (testplugin_old.cpp). Each call of GetModules reports
// the language it's told then, as "host.language.now=<language>".
//
// MPQDRAFT_TEST_CANT_PATCH gives it a CanPatchExecutable, which returns FALSE,
// or with the value "ask", TRUE. Otherwise it's left out. It reports the
// program it's asked about as "canpatch.program=<file name>", and the process
// as "canpatch.pid=<ID>". It always reports the warning "Partly tested", and
// when it refuses, the error "Wrong game version". When GetModules gets too
// little room, it reports the error "No file chosen". MPQDRAFT_TEST_NO_MESSAGE
// leaves out those errors, and MPQDRAFT_TEST_MESSAGE_NOT_UTF8 has them give
// text that isn't UTF-8.
//
// CheckReady reports what it's told, as "ready.<what>=<value>"; see
// checkReady2, and its settings as "ready.settings=<name>=<value>|...".
// MPQDRAFT_TEST_NOT_READY makes it report the error "No file chosen".
// MPQDRAFT_TEST_WARN makes it report two warnings, "Untested game version" and
// "Café". MPQDRAFT_TEST_LONG_WARNING makes it report a warning of 4095 'a's,
// then "é" and "b", so that the é is across the 4096th byte.
// MPQDRAFT_TEST_NO_CHECK leaves out CheckReady.
// MPQDRAFT_TEST_LATE_REPORT makes it keep the context it's asked with, in the
// environment variable MPQDRAFT_TEST_READY_CONTEXT, and first report the error
// "Too late" through the one kept there by a plugin asked before it, as a
// thread of that plugin still running would.
//
// MPQDRAFT_TEST_PREPARE gives it a PrepareGame, which reports the process and
// thread it's called in as "launch.pid=<ID>" and "launch.thread=<ID>", the host
// it last got as "launch.where=setup" or "launch.where=game" and
// "launch.language=<language>", and what it's told, as the game's lines in
// testplugin2_game.cpp: "launch.game", "launch.target", "launch.version",
// "launch.mpqs=<file name>|...", "launch.plugins", "launch.settings" and
// "launch.ownmodule.file". With the value "fail", it then reports the error
// "Not prepared" to MPQDraft and stops the game, with "silentfail" it stops the
// game without reporting anything, and with "warn" it reports the warning
// "Barely prepared". If MPQDRAFT_TEST_PREPARE_FILE names a file, PrepareGame
// writes "prepared" to it.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tests/testplugin.h"

std::string pluginList(const MPQDRAFTPLUGININFO2* lpPlugins, DWORD nPlugins, DWORD cbPluginInfo)
{
	std::string list;
	for (DWORD i = 0; i < nPlugins; i++)
	{
		const MPQDRAFTPLUGININFO2* lpInfo = (const MPQDRAFTPLUGININFO2*)((const BYTE*)lpPlugins + i * cbPluginInfo);
		list += (i ? "|" : "") + std::string(lpInfo->lpszID) + ":" + lpInfo->lpszName + ":" + lpInfo->lpszVersion;
	}
	return list;
}

std::string settingList(const MPQDRAFTSETTING2* lpSettings, DWORD nSettings, DWORD cbSetting, bool bFileContents)
{
	std::string list;
	for (DWORD i = 0; i < nSettings; i++)
	{
		const MPQDRAFTSETTING2* lpSetting = (const MPQDRAFTSETTING2*)((const BYTE*)lpSettings + i * cbSetting);
		std::string value = lpSetting->lpszValue;
		if (bFileContents && !strcmp(lpSetting->lpszName, "mod_file") && !value.empty())
		{
			FILE* pFile = fopen(value.c_str(), "rb");
			char szContents[256] = "";
			const size_t nRead = pFile ? fread(szContents, 1, sizeof(szContents) - 1, pFile) : 0;
			if (pFile)
				fclose(pFile);
			value = pFile ? std::string(szContents, nRead) : "(missing " + value + ")";
		}
		list += (i ? "|" : "") + std::string(lpSetting->lpszName) + "=" + value;
	}
	return list;
}

// The host from GetMPQDraftPlugin2, which stays valid while the plugin is loaded
static const MPQDRAFTHOST2* g_lpHost = NULL;

// Reports why a call fails, as MPQDRAFT_TEST_NO_MESSAGE and MPQDRAFT_TEST_MESSAGE_NOT_UTF8 say
static void reportFailure(const MPQDRAFTCALL2* lpCall, const char* lpszReason)
{
	if (!isSet("MPQDRAFT_TEST_NO_MESSAGE"))
		lpCall->Report(lpCall, MPQDRAFT_REPORT_ERROR, isSet("MPQDRAFT_TEST_MESSAGE_NOT_UTF8") ? "No file \xe9" : lpszReason);
}

static BOOL WINAPI getModules2(const MPQDRAFTCALL2* lpCall, MPQDRAFTMODULE2* lpModules, DWORD nCapacity, LPDWORD lpnModules)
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
	{
		reportFailure(lpCall, "No file chosen");
		return FALSE;
	}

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

static BOOL WINAPI initializePlugin2(const MPQDRAFTSERVER2* lpServer)
{
	startInGame(lpServer);
	return initialize();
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

	report(("ready.plugins=" + pluginList(lpContext->lpPlugins, lpContext->nPlugins, lpContext->cbPluginInfo)).c_str());

	if (lpContext->cbSize >= MPQDRAFTREADINESS2_SIZE_V1)
		report(("ready.settings=" + settingList(lpContext->lpSettings, lpContext->nSettings, lpContext->cbSetting, false)).c_str());

	if (isSet("MPQDRAFT_TEST_NOT_READY"))
		lpContext->Report(lpContext, MPQDRAFT_REPORT_ERROR, "No file chosen");
	if (isSet("MPQDRAFT_TEST_WARN"))
	{
		lpContext->Report(lpContext, MPQDRAFT_REPORT_WARNING, "Untested game version");
		lpContext->Report(lpContext, MPQDRAFT_REPORT_WARNING, "Caf\xC3\xA9");
	}
	if (isSet("MPQDRAFT_TEST_LONG_WARNING"))
		lpContext->Report(lpContext, MPQDRAFT_REPORT_WARNING, (std::string(4095, 'a') + "\xC3\xA9" "b").c_str());
	if (isSet("MPQDRAFT_TEST_LATE_REPORT"))
	{
		char szKept[32] = "";
		if (GetEnvironmentVariableA("MPQDRAFT_TEST_READY_CONTEXT", szKept, sizeof(szKept)))
		{
			const MPQDRAFTREADINESS2* lpKept = (const MPQDRAFTREADINESS2*)(UINT_PTR)strtoul(szKept, NULL, 16);
			lpKept->Report(lpKept, MPQDRAFT_REPORT_ERROR, "Too late");
		}
		snprintf(szKept, sizeof(szKept), "%lx", (unsigned long)(UINT_PTR)lpContext);
		SetEnvironmentVariableA("MPQDRAFT_TEST_READY_CONTEXT", szKept);
	}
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

	report(("launch.plugins=" + pluginList(lpLaunch->lpPlugins, lpLaunch->nPlugins, lpLaunch->cbPluginInfo)).c_str());
	report(("launch.settings=" + settingList(lpLaunch->lpSettings, lpLaunch->nSettings, lpLaunch->cbSetting, true)).c_str());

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

static BOOL WINAPI cantPatch2(const MPQDRAFTCALL2* lpCall, LPCSTR lpszEXEFileName)
{
	report(("canpatch.program=" + std::string(lpszEXEFileName ? fileNameOf(lpszEXEFileName) : "(null)")).c_str());
	report(("canpatch.pid=" + std::to_string(GetCurrentProcessId())).c_str());

	char szWhat[32] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_CANT_PATCH", szWhat, sizeof(szWhat));
	lpCall->Report(lpCall, MPQDRAFT_REPORT_WARNING, "Partly tested");
	if (!strcmp(szWhat, "ask"))
		return TRUE;
	reportFailure(lpCall, "Wrong game version");
	return FALSE;
}

// The optional functions are left out, to check that MPQDraft copes
static MPQDRAFTPLUGIN2 g_plugin2 = {
	sizeof(MPQDRAFTPLUGIN2),
	NULL,	// CanPatchExecutable
	NULL,	// CheckReady
	getModules2,
	initializePlugin2,
	NULL,	// OnGameExit
	NULL,	// OnMPQChange
	NULL,	// OnGameWindow
	NULL,	// PrepareGame
};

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
	g_plugin2.PrepareGame = isSet("MPQDRAFT_TEST_PREPARE") ? prepareGame2 : NULL;
	addGameCallbacks(g_plugin2);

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
