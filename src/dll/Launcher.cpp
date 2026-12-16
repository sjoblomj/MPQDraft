/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Launcher.cpp : The patcher DLL's starter side, run in the program that starts the game:
// asking the plugins to prepare it, starting it patched, and waiting for it

#include "dll/GameState.h"
#include "core/PathText.h"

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

// Why a plugin can't be used with the game's program, by its path in UTF-8, when the plugin doesn't say
static std::string DescribeRefusedProgram(IN const std::string &target, IN const std::string &version)
{
	std::string text = "Can't be used with this copy of the game (" + fileNameOf(target, CODE_PAGE_UTF8);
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
		std::string reason;
		if (!pPlugin || pPlugin->CanPatchExecutable(lpszTargetPath, reason))
			continue;

		// Its own reason, if it gives one in UTF-8
		if (!IsValidUtf8(reason))
			reason.clear();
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
		FindPluginSettings(server, lpModules[iModule].dwComponentID, text.settings, target, settings);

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

// A game MPQDraftPatchStart has started, for MPQDraftPatchWait: when, what, the process of the program that was started, to ask what it exited with, and how to tell that the game has ended
struct MPQDRAFTPATCHSESSION
{
	DWORD dwStartTick;
	// How long the game has to run for to count as patched, when nothing in the report file says
	DWORD dwShortestRunMs;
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
extern "C" PatchResult WINAPI MPQDraftPatchStart(IN const MPQDRAFTPATCHREQUEST *lpRequest, OUT MPQDRAFTPATCHSESSION **lplpSession)
{
	if (!lplpSession)
		return PatchResult::InvalidRequest;
	*lplpSession = NULL;

	// Every pointer has to be there before anything reads them. Release builds have no asserts, so this is checked for real.
	const char* lpszLimitError = checkPatchRequest(lpRequest);
	// Nothing can be reported without a usable request, and the result says why
	if (lpszLimitError && (!lpRequest || lpRequest->cbSize != sizeof(MPQDRAFTPATCHREQUEST)))
	{
		QDebugWriteEntry("MPQDraftPatchStart : %s", lpszLimitError);
		return PatchResult::InvalidRequest;
	}

	const MPQDRAFTPATCHREQUEST &request = *lpRequest;
	// This side's own log, in the program that starts the game, which keeps it until the DLL is unloaded
	if (!lpszLimitError && request.lpszDebugLogFolder && request.lpszDebugLogFolder[0] && !QDebugIsLogging())
		QDebugOpenLogFileIn(request.lpszDebugLogFolder, "MPQDraft Starter", NULL, 0);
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
		return PatchResult::InvalidRequest;
	}

	// Create a new context from the request, which has been checked above
	const std::string mpqDraftDir = CallerFolder();
	OWNPATCHCONTEXT context;
	if (!CreatePatchContext(request, mpqDraftDir.c_str(), context))
	{
		const DWORD dwError = GetLastError();
		ReportOwnError(lpszReportFile, "MPQDraft could not set up the patch.\n\n" + describeSystemError(dwError, SystemMessage(dwError)));
		return PatchResult::Failed;
	}

	// The plugins get to prepare before the game's process exists, and may stop it from starting. Those the caller has loaded keep the host they got then.
	SetSetupHost(request.lpHost);
	const BOOL bPrepared = PrepareGame(context.lpContext, lpszTargetPath, request.nMPQs, request.lplpszMPQs);
	SetSetupHost(NULL);
	if (!bPrepared)
	{
		CloseContext(context.hContext, context.lpContext);
		CloseHandle(context.hRunning);
		return PatchResult::StoppedByPlugin;
	}

	MPQDRAFTPATCHSESSION *lpSession = new MPQDRAFTPATCHSESSION;
	lpSession->program = request.lpszProgramPath;
	lpSession->target = lpszTargetPath;
	lpSession->nShuntCount = request.nShuntCount;
	lpSession->hProcess = NULL;
	lpSession->reportFile = lpszReportFile;
	memcpy(lpSession->szRunningName, context.lpContext->szRunningName, sizeof(lpSession->szRunningName));
	lpSession->szRunningName[sizeof(lpSession->szRunningName) - 1] = '\0';

	// Now we have a context. Everything else that's part of the patching process will be done by CreateAndPatchProcess.
	PROCESS_INFORMATION processInfo;
	memset(&processInfo, 0, sizeof(processInfo));
	// Nothing of how the starter itself was started: its standard handles, which the game doesn't inherit, the C runtime's list of inherited handles, or a shortcut's window state and title
	STARTUPINFOA si;
	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	std::string commandLine = buildCommandLine(request.lpszProgramPath, request.lpszParameters ? request.lpszParameters : "");
	const std::string startFolder = request.lpszStartFolder ? request.lpszStartFolder : parentDirectory(request.lpszProgramPath);

	lpSession->dwStartTick = GetTickCount();
	lpSession->dwShortestRunMs = request.dwShortestRunMs ? request.dwShortestRunMs : 2000;
	DWORD dwFailedAt = 0;

	NEWPROCESS process;
	process.lpszApplicationName = request.lpszProgramPath;
	process.lpszCommandLine = &commandLine[0];
	process.lpszCurrentDirectory = startFolder.c_str();
	process.lpStartupInfo = &si;

	// The first process of this patch
	MPQDRAFTPATCHERDATA patcherData;
	patcherData.hPatchContext = context.hContext;
	patcherData.hRunning = context.hRunning;
	patcherData.nShuntRemaining = request.nShuntCount;

	const BOOL bRetVal = CreateAndPatchProcess(process, patcherData, (LPPATCHERENTRYPOINT)MPQDraftInitialize, &processInfo, &dwFailedAt);
	const DWORD dwError = bRetVal ? ERROR_SUCCESS : GetLastError();

	// We're going to close the handles here because if injecting it into the process succeeded, that process will now have a reference to the context, so it will stay put. If injection failed, we need to close the context anyway, as part of clean-up.
	CloseContext(context.hContext, context.lpContext);
	CloseHandle(context.hRunning);

	if (!bRetVal)
	{
		// CreateAndPatchProcess has closed the process, and its handles
		const std::string &program = lpSession->program;
		ReportOwnError(lpszReportFile, dwFailedAt == PATCH_FAILED_AT_START ? describeStartError(program, dwError, SystemMessage(dwError))
			: dwFailedAt == PATCH_FAILED_64_BIT ? describe64BitProgram(program)
			: describeInjectionError(program, dwError, SystemMessage(dwError)));
		delete lpSession;
		return PatchResult::Failed;
	}

	// The game is running now, and MPQDraftPatchWait waits for it to finish
	CloseHandle(processInfo.hThread);
	lpSession->hProcess = processInfo.hProcess;
	*lplpSession = lpSession;
	return PatchResult::Started;
}

// Exported. After MPQDraftPatchStart: waits for the game to end, and frees the session. It calls no plugin, and can be on another thread than the game was started on.
extern "C" PatchResult WINAPI MPQDraftPatchWait(IN MPQDRAFTPATCHSESSION *lpSession)
{
	if (!lpSession)
		return PatchResult::InvalidRequest;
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
		if (GetTickCount() - session->dwStartTick < session->dwShortestRunMs)
			return PatchResult::Failed;	// Doesn't look good

		return PatchResult::Patched;
	}

	// The game notes in the file that it was patched, and reports what stops it; see "Telling why the patch failed"
	switch (judgeGameReports(readGameReportFile(lpszReportFile)))
	{
		case GAME_PATCHED:
			return PatchResult::Patched;

		case GAME_STOPPED_BY_PLUGIN:
			// The plugin has told the user why, as when one stops the game from starting
			return PatchResult::StoppedByPlugin;

		case GAME_FAILED:
			break;

		case GAME_NOT_PATCHED:
			// Nothing says that anything was patched, or why not. If the program we started is the one to patch, at once, then it did start, and if it also ran for a while, the likeliest reason is that it couldn't write to the file. That isn't called a failure: it's judged by how long it ran, as without a file.
			if (!session->nShuntCount && !_stricmp(session->program.c_str(), session->target.c_str()) && GetTickCount() - session->dwStartTick >= session->dwShortestRunMs)
				return PatchResult::Patched;

			// Otherwise we say what we can
			ReportOwnError(lpszReportFile, describeNotPatched(session->program, session->target, session->nShuntCount, bExitCodeKnown != FALSE, dwExitCode));
			break;
	}

	return PatchResult::Failed;
}

// Exported. The patcher function that is the border between MPQDraft and the MPQDraftDLL, the latter performing all patching itself: starts the game, and waits for it to end
extern "C" PatchResult WINAPI MPQDraftPatch(IN const MPQDRAFTPATCHREQUEST *lpRequest)
{
	MPQDRAFTPATCHSESSION *lpSession = NULL;
	const PatchResult result = MPQDraftPatchStart(lpRequest, &lpSession);
	if (result != PatchResult::Started)
		return result;

	return MPQDraftPatchWait(lpSession);
}
