/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// GameLauncher.h : Starts a patched game, for MPQDraft's wizard, its command
// line and SEMPQs, which only fill in a GameLaunch and show the result in their
// own way. It loads the patcher DLL, asks it to patch, and collects what's
// reported in the game.
//
// It's built into the SEMPQ stub too, which must stay small and free of Qt, so
// it only uses what the stub has: LaunchPaths, GameReports and PatchLimits.

#ifndef GAMELAUNCHER_H
#define GAMELAUNCHER_H

#include <string>
#include <vector>
#include "core/GameReports.h"
#include "core/PatcherApi.h"
#include "core/PatchTarget.h"
#include "core/AnsiPath.h"
#include "core/System.h"

// Everything a game is started with. The paths, and the parameters, are in the
// system code page, which the patcher takes.
struct GameLaunch
{
	// The patcher DLL to load, and whether it's a copy for this launch only,
	// which is deleted once it's done with
	AnsiPath patcherDLLPath;
	bool deletePatcherDLL = false;

	AnsiPath programPath;		// The program to start
	std::string parameters;		// What it's started with after its own path, and after what its game always needs
	AnsiPath startFolder;		// The folder it's started in, or empty for its own
	// The program the MPQs and plugins are for, which the one started may start
	// in turn, or empty for the same
	AnsiPath targetPath;
	unsigned int flags = 0;		// MPQD_*
	unsigned int shuntCount = 0;

	// The MPQs, of which later ones have the higher priority
	std::vector<AnsiPath> mpqs;
	std::vector<MPQDRAFTPLUGINMODULE> modules;

	// The language new-style plugins are told, or empty for the Windows display language
	std::string language;
	// The host the plugins the caller has loaded already got (see GetSetupHost),
	// or NULL if it has none loaded. It must outlast start().
	const MPQDRAFTHOST2 *host = NULL;
	// Whether what's reported in the game is collected. Without, errors in the
	// game are shown in a window there.
	bool collectReports = true;
	// The folder the debug log is written to, in the game too, or empty for
	// none: MPQDRAFT_DEBUG_LOG's, unless it's changed (see common/QDebug.h)
	AnsiPath debugLogFolder = AnsiPath(::debugLogFolder());

	// The program, the one to patch, the flags, the shunt count and the
	// parameters, from a target found by its path rather than the registry
	void setTarget(const PatchTarget& target);
};

// What a game MPQDraft patches itself is started with, by the patch wizard or
// the command line: the target, the MPQs, of which later ones have the higher
// priority, the plugins' modules, and a copy of the patcher DLL for this launch
// only. The plugins, which MPQDraft has loaded already, are told its language,
// and prepare the game with the host they have.
GameLaunch patchLaunch(const PatchTarget& target, const std::vector<std::string>& mpqs,
	const std::vector<MPQDRAFTPLUGINMODULE>& modules, const std::string& patcherDLLPath);

// How a launch went
enum class LaunchOutcome
{
	NotStarted,			// Nothing has been started yet
	Running,			// start() succeeded, and wait() hasn't been called
	Patched,			// The game was patched, and has ended
	StoppedByPlugin,	// A plugin stopped the game, and has told the user why itself
	Failed				// It couldn't be started or patched. The reports say why.
};

// The words describeLaunchProblem puts around the reasons, in UTF-8, so each
// program can have them in its own language. The two headings come right
// before the plugins' errors.
struct LaunchProblemTexts
{
	std::string pluginStopped = "A plugin stopped the game from starting:\n\n";
	std::string pluginReported = "A plugin reported a problem in the game:\n\n";
	std::string failed = "The patch was unsuccessful.";
};

// What the user is told after a launch, in UTF-8, or an empty string if there's
// nothing to tell: MPQDraft's own reasons, which are in English, one to a
// paragraph, and then the errors the plugins reported. If nothing was reported,
// only that it failed, unless a plugin stopped the game, which has then said
// why itself.
std::string describeLaunchProblem(LaunchOutcome outcome, const std::vector<GameReport>& reports,
	const LaunchProblemTexts& texts = LaunchProblemTexts());

class GameLauncher
{
public:
	explicit GameLauncher(const GameLaunch& launch);
	// Waits for a game that's running, and cleans up after it
	~GameLauncher();

	GameLauncher(const GameLauncher&) = delete;
	GameLauncher& operator=(const GameLauncher&) = delete;

	// Starts the game, patched, asking the plugins that prepare it on this
	// thread. Returns false if it wasn't started: outcome() and reports() then
	// say why. Only once.
	bool start();

	// After start() has returned true, waits for the game to end, and collects
	// what was reported. It calls no plugin, and can be on another thread.
	void wait();

	LaunchOutcome outcome() const { return m_outcome; }
	bool succeeded() const { return m_outcome == LaunchOutcome::Patched; }

	// What was reported, once start() has failed or wait() has returned. Why
	// MPQDraft itself couldn't start or patch the game is among them, as
	// errors without a plugin's name (see describeOwnErrors).
	const std::vector<GameReport>& reports() const { return m_reports; }

private:
	// Ends a launch that failed, with the reason added to the reports if one is given
	void fail(LaunchOutcome outcome, const std::string& reason);
	void collectReports();
	void release();

	GameLaunch m_launch;
	LibraryHandle m_hPatcherDLL = NULL;
	MPQDraftPatchWaitPtr m_pfnWait = NULL;
	MPQDRAFTPATCHSESSION *m_lpSession = NULL;
	std::string m_reportFile;
	LaunchOutcome m_outcome = LaunchOutcome::NotStarted;
	std::vector<GameReport> m_reports;
};

#endif // GAMELAUNCHER_H
