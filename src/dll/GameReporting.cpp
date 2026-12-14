/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// GameReporting.cpp : What the game reports to whoever started it, and crashes

#include "dll/GameState.h"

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

void WriteReportTo(IN LPCSTR lpszFile, IN const GameReport &report)
{
	WriteLineTo(lpszFile, formatGameReport(report));
}

// Writes a report made in the game, under the number of the game's process it was made in
static void WriteGameReport(IN const GameReport &report)
{
	GameReport inProcess = report;
	inProcess.process = g_patch.nEarlierTargets + 1;
	WriteReportTo(g_patch.szReportFile, inProcess);
}

/*
	Telling why the patch failed. When the patch fails, whoever started the game, which is MPQDraft, its command line or a SEMPQ, has to tell the user why, and for most failures only we know. So we report an error for each, to the file that collects the plugins' reports, under no plugin's name, and it's shown with theirs once the game has ended. The text is English, as we have no translations here.

	This goes for failures in the game too, which used to be shown in a window there, with the starter left to guess that something had gone wrong from how soon the game ended. If nothing collects the reports, they still are.

	We also note in the file when the game has been patched, and when a plugin has stopped it; see judgeGameReports. With that, MPQDraftPatchWait can tell a patched game that ended at once from one that was never patched.
*/

// Windows' text for an error code, in the system code page, or an empty string if it has none
std::string SystemMessage(IN DWORD dwError)
{
	char szMessage[512] = "";
	FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, dwError, 0, szMessage, sizeof(szMessage), NULL);
	return szMessage;
}

// Reports an error of our own, in the system code page, to the file that collects the reports, if there is one
void ReportOwnError(IN LPCSTR lpszFile, IN const std::string &message)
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
void FatalGameError(IN const std::string &message)
{
	if (g_patch.szReportFile[0])
		ReportOwnError(g_patch.szReportFile, message);
	else
		MessageBoxA(NULL, gameErrorWindowText(message).c_str(), "MPQDraft Error", MB_OK | MB_ICONSTOP);
}

void WriteGameNote(IN const char *lpszNote)
{
	WriteLineTo(g_patch.szReportFile, formatGameNote(lpszNote));
}

void WINAPI Server2Report(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwSeverity, IN LPCSTR lpszMessage)
{
	const PLUGINSERVER2ENTRY *lpEntry = FindServer2(lpServer);
	if (!lpEntry || !lpszMessage || !g_patch.szReportFile[0])
		return;

	GameReport report;
	report.severity = dwSeverity;
	// The servers are in the order of the plugins
	const size_t iPlugin = lpEntry - g_plugins.PluginServers2;
	if (iPlugin < g_plugins.pluginTexts.size())
		report.plugin = g_plugins.pluginTexts[iPlugin].name;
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
	if (iPlugin < g_plugins.pluginTexts.size())
		name = g_plugins.pluginTexts[iPlugin].name;

	char szFile[MPQDRAFT_MAX_PATH];
	if (name.empty() && iPlugin < MAX_MPQDRAFT_PLUGINS && g_plugins.hPluginModules[iPlugin]
		&& GetModuleFileNameA(g_plugins.hPluginModules[iPlugin], szFile, sizeof(szFile)))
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
void ReportPluginCrash(IN DWORD iPlugin, IN LPCSTR lpszCall, IN EXCEPTION_RECORD *lpRecord, IN CONTEXT *lpContext)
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
		if (g_plugins.hPluginModules[iPlugin] && g_plugins.hPluginModules[iPlugin] == hModule)
			return iPlugin;
	}
	return MAX_MPQDRAFT_PLUGINS;
}

CRASHREPORT g_crashReport;

BOOL BeginCrashReport()
{
	const LONG dwThread = (LONG)GetCurrentThreadId();
	const LONG dwReporter = InterlockedCompareExchange(&g_crashReport.dwReportingThread, dwThread, 0);
	if (dwReporter == 0)
		return TRUE;

	// The same thread, crashing as it reports, mustn't wait for itself
	if (dwReporter != dwThread)
	{
		for (int iWait = 0; iWait < 100 && !InterlockedCompareExchange(&g_crashReport.bReported, 0, 0); iWait++)
			Sleep(50);
	}
	return FALSE;
}

void EndCrashReport()
{
	InterlockedExchange(&g_crashReport.bReported, TRUE);
}

LONG WINAPI GameCrashFilter(IN EXCEPTION_POINTERS *lpPointers)
{
	// Only the first crash is reported, of this and of plugins' calls: if reporting it crashes too, it just goes on, and another thread that crashes meanwhile waits for the report first
	if (g_patch.szReportFile[0] && BeginCrashReport())
	{
		EXCEPTION_RECORD *lpRecord = lpPointers->ExceptionRecord;
		const DWORD iPlugin = PluginAt(lpRecord->ExceptionAddress);

		GameReport report;
		report.severity = MPQDRAFT_REPORT_ERROR;
		if (iPlugin < MAX_MPQDRAFT_PLUGINS)
			report.plugin = PluginReportName(iPlugin);
		report.message = ansiToUtf8(ReportCrashDetails(iPlugin < MAX_MPQDRAFT_PLUGINS ? "Crashed" : "The game crashed", lpRecord, lpPointers->ContextRecord));
		WriteGameReport(report);
		EndCrashReport();
	}

	const LONG nPrevious = pfnPreviousCrashFilter ? pfnPreviousCrashFilter(lpPointers) : EXCEPTION_CONTINUE_SEARCH;
	if (nPrevious == EXCEPTION_CONTINUE_EXECUTION || !g_patch.szReportFile[0])
		return nPrevious;

	TerminateProcess(GetCurrentProcess(), lpPointers->ExceptionRecord->ExceptionCode);
	return EXCEPTION_EXECUTE_HANDLER;
}
