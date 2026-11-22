/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// GameReports.h : What new-style plugins tell MPQDraft from inside the game,
// with MPQDRAFTSERVER2::Report.
//
// The game is another process, which may crash or be ended at any time, so the
// reports go through a file: whoever starts the game names one with the
// patcher DLL's MPQDraftSetReportFile, the patcher adds a line to it for each
// report as it's made, and the file is read once the game has ended.
//
// Each line is "<severity>\t<plugin's name>\t<message>", in UTF-8, where the
// severity is the number of one of MPQDRAFT_REPORT_*. In the name and the
// message, a backslash, tab, line feed and carriage return are written as
// "\\", "\t", "\n" and "\r".

#ifndef GAMEREPORTS_H
#define GAMEREPORTS_H

#include <string>
#include <vector>

struct GameReport
{
	unsigned int severity;	// MPQDRAFT_REPORT_ERROR, MPQDRAFT_REPORT_WARNING or MPQDRAFT_REPORT_INFO
	std::string plugin;		// The plugin's name, in UTF-8
	std::string message;	// In UTF-8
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

// "error", "warning" or "info"
const char* gameReportSeverityName(unsigned int severity);

// A report as the command line prints it and logs it, in UTF-8, without a
// line break at the end: "[<severity>] <plugin's name>: <message>". The
// lines of a message after its first are indented by four spaces.
std::string formatGameReportLine(const GameReport& report);

// Writes the reports to a file, by its path in the system code page, each as
// formatGameReportLine gives it, in UTF-8 with Windows line ends. The file is
// replaced, also when there are no reports. Returns false if it can't be
// written.
bool writeGameReportLog(const std::string& path, const std::vector<GameReport>& reports);

#ifdef _WIN32
#include <windows.h>

// Has the patcher DLL collect the reports of the next game it starts, in a
// new temporary file. Returns the file's path in the system code page, for
// finishCollectingGameReports, or an empty string if they can't be collected.
std::string startCollectingGameReports(HMODULE hPatcherDLL);

// Once the game has ended, returns the reports it made, deletes the file, and
// has the patcher DLL stop collecting. An empty path gives no reports.
std::vector<GameReport> finishCollectingGameReports(HMODULE hPatcherDLL, const std::string& reportFile);
#endif

#endif // GAMEREPORTS_H
