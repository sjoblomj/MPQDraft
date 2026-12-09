/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testplugin2_game.cpp : The new-style test plugins in the game; see
// testplugin.h. Only the ones the tests run in a game have this:
// TestPlugin2, TestPluginDiablo and TestPluginRelated.
//
// When it's initialized in a game, the plugin reports "plugin.server=valid"
// if it got a usable server, "plugin.ownmodule=found" if the server could find
// the plugin's own file, as module 0, and "plugin.smallbuffer=refused" if the
// server refused to write the file name to a buffer too small for it. If the
// plugin's own path has an e with an acute accent in UTF-8, it reports
// "plugin.ownmodule.utf8=1". It also reports the file name it found for
// itself, as "plugin.ownmodule.file=<name>".
//
// It then reports what its server says it's used with, as CheckReady does:
// "game.game=<game>", "game.target=<file name>", "game.version=<version>",
// "game.depth", "game.earlier", "game.parent=<file name>",
// "game.plugins=<id>:<name>:<version>|..." and "game.settings=<name>=<value>|...".
// File settings are given as the file's contents, or "(missing <path>)" if it
// can't be read. If MPQDRAFT_TEST_PREPARE_FILE names a file, it reports what
// the file has as "plugin.prepared=<contents>", which PrepareGame writes.
//
// MPQDRAFT_TEST_REPORTS makes it report to MPQDraft through its server when
// it's initialized in a game: the error "Missing file", the warning "Old
// version", the information "Started", then "Caf<e acute>" on two lines with a
// tab and a backslash, as "Caf<e acute>\n\tsecond\\line", a message with the
// severity 99, "Unknown severity", and a NULL message. In OnGameExit, if it has
// one, it reports the information "Exiting". It adds "plugin.report=called" to
// the test's own report, or "unsupported" if the server has no Report.
//
// MPQDRAFT_TEST_ON_EXIT gives it an OnGameExit, which reports
// "plugin.gameexit=1", and then reads patch.txt through Storm, as
// "plugin.gameexit.read=<contents>", or "(none)" if it can't. Otherwise it's
// left out. MPQDRAFT_TEST_EXIT_ARCHIVE names an archive that it opens and
// closes through Storm in OnGameExit, reporting "plugin.gameexit.archive=1",
// or 0 if it can't.
//
// MPQDRAFT_TEST_OPEN_MPQS makes it list the open MPQs, and read the file it
// names from each, when it's initialized in a game, and again in OnGameExit if
// it has one. It reports, with the prefix "plugin.init" or "plugin.gameexit":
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
// MPQDRAFT_TEST_MPQ_CHANGES gives it an OnMPQChange, which reads the file it
// names from the MPQ, and reports every change so far as
// "plugin.mpqchanges=<change>:<kind>:<priority>:<mpq>:<patch index>=<contents>|...",
// as for MPQDRAFT_TEST_OPEN_MPQS, with the change "opened", "closing" or "closed", and the
// contents "invalid" if the MPQ can't be read.
//
// MPQDRAFT_TEST_WINDOW gives it an OnGameWindow, which reports
// "plugin.window=<title>:visible", or ":hidden" if the window isn't visible,
// "plugin.window.thread=main" if it's called on the thread that
// InitializePlugin was, or "other", and "plugin.window.mpqs=<count>", the
// number of open MPQs the server gives then.

#include <stdio.h>
#include <string.h>
#include <vector>
#include "tests/testplugin.h"

const MPQDRAFTSERVER2* g_lpServer = NULL;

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

static void reportGameContext(const MPQDRAFTSERVER2* lpServer)
{
	if (!lpServer || lpServer->cbSize < MPQDRAFTSERVER2_SIZE_V1)
	{
		report("game.game=unsupported");
		return;
	}

	report(("game.game=" + std::string(lpServer->lpszGame)).c_str());
	report(("game.target=" + std::string(fileNameOf(lpServer->lpszTargetPath))).c_str());
	report(("game.version=" + std::string(lpServer->lpszGameVersion)).c_str());

	char szProcess[64];
	snprintf(szProcess, sizeof(szProcess), "game.depth=%lu", (unsigned long)lpServer->nProcessDepth);
	report(szProcess);
	snprintf(szProcess, sizeof(szProcess), "game.earlier=%lu", (unsigned long)lpServer->nEarlierGameProcesses);
	report(szProcess);
	report(("game.parent=" + std::string(fileNameOf(lpServer->lpszParentPath))).c_str());

	// The Storm the plugin would call, by the name HookFunction takes for it
	char szStorm[MAX_PATH] = "(none)";
	HMODULE hStorm = lpServer->FindModule(lpServer, "Storm.dll");
	if (hStorm)
		GetModuleFileNameA(hStorm, szStorm, sizeof(szStorm));
	report(("game.storm=" + std::string(fileNameOf(szStorm))).c_str());

	report(("game.plugins=" + pluginList(lpServer->lpPlugins, lpServer->nPlugins, lpServer->cbPluginInfo)).c_str());
	report(("game.settings=" + settingList(lpServer->lpSettings, lpServer->nSettings, lpServer->cbSetting, true)).c_str());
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

		char szContents[256];
		DWORD nSize = 0;
		std::string contents;
		if (g_lpServer->ReadMPQFile(g_lpServer, mpq.dwMPQID, szName, szContents, sizeof(szContents) - 1, &nSize))
			contents.assign(szContents, nSize);
		else
			contents = readError();

		line += (i ? "|" : "") + std::string(mpq.dwKind <= 4 ? kinds[mpq.dwKind] : kinds[0]) + ":" + std::to_string(mpq.dwPriority)
			+ ":" + fileNameOf(mpq.szFileName) + ":" + (mpq.dwPatchIndex == MPQDRAFT_NOT_A_PATCH_MPQ ? std::string("-") : std::to_string(mpq.dwPatchIndex))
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

void startInGame(const MPQDRAFTSERVER2* lpServer)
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
			char szLine[MPQDRAFT_MAX_PATH + 32];
			snprintf(szLine, sizeof(szLine), "plugin.ownmodule.file=%s", fileNameOf(szModule));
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
	g_mpqChanges += std::string(g_mpqChanges.empty() ? "" : "|")
		+ (dwChange == MPQDRAFT_MPQ_OPENED ? "opened" : dwChange == MPQDRAFT_MPQ_CLOSING ? "closing" : dwChange == MPQDRAFT_MPQ_CLOSED ? "closed" : "(unknown)")
		+ ":" + (lpMPQ->dwKind <= 4 ? kinds[lpMPQ->dwKind] : kinds[0]) + ":" + std::to_string(lpMPQ->dwPriority) + ":" + fileNameOf(lpMPQ->szFileName)
		+ ":" + (lpMPQ->dwPatchIndex == MPQDRAFT_NOT_A_PATCH_MPQ ? std::string("-") : std::to_string(lpMPQ->dwPatchIndex))
		+ "=" + contents;
	report(("plugin.mpqchanges=" + g_mpqChanges).c_str());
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

void addGameCallbacks(MPQDRAFTPLUGIN2& plugin)
{
	plugin.OnGameExit = isSet("MPQDRAFT_TEST_ON_EXIT") || crashesIn("exit") || isSet("MPQDRAFT_TEST_INTERFACE_FROM") ? onGameExit2 : NULL;
	plugin.OnMPQChange = isSet("MPQDRAFT_TEST_MPQ_CHANGES") || crashesIn("mpq") || hooks("onmpq") ? onMPQChange2 : NULL;
	plugin.OnGameWindow = isSet("MPQDRAFT_TEST_WINDOW") || crashesIn("window") ? onGameWindow2 : NULL;
}
