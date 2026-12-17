/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "core/GameLauncher.h"
#include "common/FunctionCast.h"
#include "core/GameData.h"
#include "core/PatchLimits.h"
#include "core/LaunchErrors.h"
#include "core/PluginLoader.h"
#include <string.h>

std::string describeLaunchProblem(LaunchOutcome outcome, const std::vector<GameReport>& reports, const LaunchProblemTexts& texts)
{
	const std::string ownErrors = describeOwnErrors(reports), pluginErrors = describePluginErrors(reports);
	std::string problem = ownErrors;
	if (!pluginErrors.empty())
	{
		if (!problem.empty())
			problem += "\n\n";
		problem += (outcome == LaunchOutcome::StoppedByPlugin ? texts.pluginStopped : texts.pluginReported) + pluginErrors;
	}
	if (problem.empty() && outcome == LaunchOutcome::Failed)
		problem = texts.failed;
	return problem;
}

void GameLaunch::setTarget(const PatchTarget& target)
{
	programPath = AnsiPath(target.programPath);
	targetPath = AnsiPath(targetProgramPath(target));
	flags = target.flags;
	shuntCount = (unsigned int)target.shuntCount;
	parameters = target.parameters;
}

GameLaunch patchLaunch(const PatchTarget& target, const std::vector<std::string>& mpqs,
	const std::vector<MPQDRAFTPLUGINMODULE>& modules, const std::string& patcherDLLPath)
{
	GameLaunch launch;
	launch.patcherDLLPath = AnsiPath(patcherDLLPath);
	launch.deletePatcherDLL = true;
	launch.setTarget(target);
	for (const std::string& mpq : mpqs)
		launch.mpqs.push_back(AnsiPath(mpq));
	launch.modules = modules;
	launch.language = GetChosenPluginLanguage();
	launch.host = GetSetupHost();
	return launch;
}

GameLauncher::GameLauncher(const GameLaunch& launch)
	: m_launch(launch)
{
}

GameLauncher::~GameLauncher()
{
	if (m_outcome == LaunchOutcome::Running)
		wait();
	collectReports();
	release();
}

void GameLauncher::collectReports()
{
	if (m_reportFile.empty())
		return;
	const std::vector<GameReport> collected = takeGameReports(m_reportFile);
	m_reportFile.clear();
	// Those of our own, from before the patcher was asked, come first
	m_reports.insert(m_reports.end(), collected.begin(), collected.end());
}

void GameLauncher::release()
{
	// Windows won't delete the DLL while it's loaded
	if (m_hPatcherDLL)
	{
		freeLibrary(m_hPatcherDLL);
		m_hPatcherDLL = NULL;
	}
	if (m_launch.deletePatcherDLL && !m_launch.patcherDLLPath.empty())
	{
		deleteFile(m_launch.patcherDLLPath.str());
		m_launch.deletePatcherDLL = false;
	}
}

// What the patcher's result means for the launch
static LaunchOutcome outcomeOf(PatchResult result)
{
	switch (result)
	{
		case PatchResult::Started:			return LaunchOutcome::Running;
		case PatchResult::Patched:			return LaunchOutcome::Patched;
		case PatchResult::StoppedByPlugin:	return LaunchOutcome::StoppedByPlugin;
		case PatchResult::Failed:
		case PatchResult::InvalidRequest:	break;
	}
	return LaunchOutcome::Failed;
}

void GameLauncher::fail(LaunchOutcome outcome, const std::string& reason)
{
	m_outcome = outcome;
	collectReports();
	if (!reason.empty())
	{
		GameReport report;
		report.severity = MPQDRAFT_REPORT_ERROR;
		report.message = reason;
		m_reports.push_back(report);
	}
	release();
}

bool GameLauncher::start()
{
	if (m_outcome != LaunchOutcome::NotStarted)
		return false;

	// Paths that don't fit the patcher's buffers would name other files
	std::vector<LPCSTR> mpqs;
	for (const AnsiPath& mpq : m_launch.mpqs)
		mpqs.push_back(mpq.c_str());
	const char* lpszPathError = checkPatchPaths(m_launch.programPath.c_str(), (DWORD)mpqs.size(), mpqs.data());
	if (!lpszPathError && !m_launch.targetPath.empty())
		lpszPathError = checkPatchPaths(m_launch.targetPath.c_str(), 0, NULL);
	if (lpszPathError)
	{
		fail(LaunchOutcome::Failed, lpszPathError);
		return false;
	}

	unsigned long error = 0;
	m_hPatcherDLL = loadLibrary(m_launch.patcherDLLPath.str(), false, error);
	if (!m_hPatcherDLL)
	{
		// It was written or unpacked a moment ago, so something has removed or blocked it since
		fail(LaunchOutcome::Failed, "MPQDraft's patcher could not be loaded. Antivirus software may have removed or blocked it.\n\n"
			+ m_launch.patcherDLLPath.toUtf8() + "\n\n" + ansiToUtf8(describeSystemError(error, systemErrorText(error, m_launch.patcherDLLPath.str()))));
		return false;
	}

	MPQDraftPatchStartPtr pfnStart = FunctionCast<MPQDraftPatchStartPtr>(findLibraryFunction(m_hPatcherDLL, "MPQDraftPatchStart"));
	m_pfnWait = FunctionCast<MPQDraftPatchWaitPtr>(findLibraryFunction(m_hPatcherDLL, "MPQDraftPatchWait"));
	if (!pfnStart || !m_pfnWait)
	{
		fail(LaunchOutcome::Failed, "MPQDraft's patcher is from another version of MPQDraft.\n\n" + m_launch.patcherDLLPath.toUtf8());
		return false;
	}

	// The errors the plugins report in the game are shown once it has ended. Without the
	// file, they're shown in the game.
	if (m_launch.collectReports)
		m_reportFile = createGameReportFile();

	// Here, so that it's the same however the game was chosen, and for one remembered earlier
	const std::string parameters = parametersForProgram(m_launch.programPath.str(), m_launch.parameters);

	MPQDRAFTPATCHREQUEST request;
	memset(&request, 0, sizeof(request));
	request.cbSize = sizeof(request);
	request.lpszProgramPath = m_launch.programPath.c_str();
	request.lpszParameters = parameters.c_str();
	request.lpszStartFolder = m_launch.startFolder.empty() ? NULL : m_launch.startFolder.c_str();
	request.lpszTargetPath = m_launch.targetPath.empty() ? NULL : m_launch.targetPath.c_str();
	request.dwFlags = m_launch.flags;
	request.nShuntCount = m_launch.shuntCount;
	request.nMPQs = (DWORD)mpqs.size();
	request.lplpszMPQs = mpqs.empty() ? NULL : mpqs.data();
	request.nModules = (DWORD)m_launch.modules.size();
	request.lpModules = m_launch.modules.empty() ? NULL : m_launch.modules.data();
	request.lpszLanguage = m_launch.language.empty() ? NULL : m_launch.language.c_str();
	request.lpszReportFile = m_reportFile.empty() ? NULL : m_reportFile.c_str();
	request.lpHost = m_launch.host;
	request.lpszDebugLogFolder = m_launch.debugLogFolder.empty() ? NULL : m_launch.debugLogFolder.c_str();

	const PatchResult result = pfnStart(&request, &m_lpSession);
	if (result != PatchResult::Started)
	{
		// Why is among what was reported: by the patcher, or by the plugin that refused the game's program, or stopped the game, while preparing for it
		m_lpSession = NULL;
		fail(outcomeOf(result), std::string());
		return false;
	}

	m_outcome = LaunchOutcome::Running;
	return true;
}

void GameLauncher::wait()
{
	if (m_outcome != LaunchOutcome::Running)
		return;

	const PatchResult result = m_pfnWait(m_lpSession);
	m_lpSession = NULL;

	collectReports();
	m_outcome = outcomeOf(result);
	release();
}
