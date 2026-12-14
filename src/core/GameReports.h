/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// GameReports.h : What new-style plugins tell MPQDraft from inside the game,
// with MPQDRAFTSERVER2::Report.
//
// The game is another process, which may crash or be ended at any time, so the
// reports go through a file: whoever starts the game names one in the patcher
// DLL's MPQDRAFTPATCHREQUEST, the patcher adds a line to it for each report as
// it's made, and the file is read once the game has ended.
//
// The file is for what the user is told: why a patch failed, and what the
// plugins reported. What a developer reads is the debug log (common/QDebug.h),
// which is only written when it's turned on.
//
// Each line is "<severity>\t<plugin's name>\t<message>", in UTF-8, where the
// severity is the number of one of MPQDRAFT_REPORT_*. In the name and the
// message, a backslash, tab, line feed and carriage return are written as
// "\\", "\t", "\n" and "\r". A report made in the game has its process
// after the message, as "\t<process>".

#ifndef GAMEREPORTS_H
#define GAMEREPORTS_H

#include <string>
#include <vector>

struct GameReport
{
	unsigned int severity;	// MPQDRAFT_REPORT_ERROR, MPQDRAFT_REPORT_WARNING or MPQDRAFT_REPORT_INFO
	std::string plugin;		// The plugin's name, in UTF-8
	std::string message;	// In UTF-8
	// Which of the game's processes made it: 1 for the first that was
	// patched, 2 for the next, when the game starts itself again, and so on.
	// 0 if it wasn't made in the game, such as before the game started.
	unsigned int process = 0;
};

// The line a report is written as, ending with a line feed. A severity that
// isn't one of MPQDRAFT_REPORT_* is written as an error.
std::string formatGameReport(const GameReport& report);

// The reports in a file's text. Lines that aren't reports are skipped.
std::vector<GameReport> parseGameReports(const std::string& text);

// The reports in a file, by its path in the system code page. None if the
// file can't be read.
std::vector<GameReport> readGameReports(const std::string& path);

// The errors among the reports, to show the user, one on each line as
// "<plugin's name>: <message>". Empty if there are none.
std::string describeGameErrors(const std::vector<GameReport>& reports);

// The errors MPQDraft's own patcher reported, which have no plugin's name, one
// to a paragraph, and those the plugins reported, as describeGameErrors gives
// them. Either is empty if there are none.
std::string describeOwnErrors(const std::vector<GameReport>& reports);
std::string describePluginErrors(const std::vector<GameReport>& reports);

// The plugins' warnings, as describeGameErrors gives errors, or an empty string
std::string describePluginWarnings(const std::vector<GameReport>& reports);

// Besides reports, the patcher notes in the file how the patch went, on lines
// that aren't reports, which parseGameReports skips:
//   "#patched"  The game was patched: the process the MPQs and plugins are for
//               has them loaded. Written in the game.
//   "#stopped"  A new-style plugin stopped the game as it started, in
//               InitializePlugin, and has told the user why itself.
std::string formatGameNote(const char* lpszNote);
extern const char* const GAME_NOTE_PATCHED;
extern const char* const GAME_NOTE_STOPPED;

// How a patch went, going by the file's text once the game has ended
enum GameOutcome
{
	GAME_PATCHED,			// Patched, and the patcher reported no error of its own
	GAME_STOPPED_BY_PLUGIN,	// A plugin stopped the game, which isn't for MPQDraft to explain
	GAME_FAILED,			// An error was reported, by the patcher or a plugin, which says why
	GAME_NOT_PATCHED		// Nothing was patched, and nothing says why
};
GameOutcome judgeGameReports(const std::string& text);

// A file's whole text, by its path in the system code page. Empty if it can't be read.
std::string readGameReportFile(const std::string& path);

// "error", "warning" or "info"
const char* gameReportSeverityName(unsigned int severity);

// A report as the command line prints it and logs it, in UTF-8, without a
// line break at the end: "[<severity>] <plugin's name>: <message>". The
// lines of a message after its first are indented by four spaces.
std::string formatGameReportLine(const GameReport& report);

// The reports as the command line prints them, each as formatGameReportLine
// gives it. When one was made in a later process of the game, which has
// started itself again, those made in the game name their process after the
// plugin's name, as "[info] <plugin's name> (process 2): <message>".
std::vector<std::string> formatGameReportLines(const std::vector<GameReport>& reports);

// Writes the reports to a file, by its path in the system code page, as
// formatGameReportLines gives them, in UTF-8 with Windows line ends. The file is
// replaced, also when there are no reports. Returns false if it can't be
// written.
bool writeGameReportLog(const std::string& path, const std::vector<GameReport>& reports);

// A new, empty temporary file for a game's reports, for the patch request.
// Returns its path in the system code page, for takeGameReports, or an empty
// string if it can't be made.
std::string createGameReportFile();

// Once the game has ended, returns the reports it made, and deletes the file.
// An empty path gives no reports.
std::vector<GameReport> takeGameReports(const std::string& reportFile);

#endif // GAMEREPORTS_H
