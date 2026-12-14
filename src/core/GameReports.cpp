/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "core/GameReports.h"
#include "core/MPQDraftPlugin.h"
#include "core/System.h"
#include <stdio.h>
#include <stdlib.h>

static unsigned int knownSeverity(unsigned int severity)
{
	return severity == MPQDRAFT_REPORT_WARNING || severity == MPQDRAFT_REPORT_INFO ? severity : MPQDRAFT_REPORT_ERROR;
}

static std::string escape(const std::string& text)
{
	std::string escaped;
	for (size_t i = 0; i < text.size(); i++)
	{
		switch (text[i])
		{
			case '\\': escaped += "\\\\"; break;
			case '\t': escaped += "\\t"; break;
			case '\n': escaped += "\\n"; break;
			case '\r': escaped += "\\r"; break;
			default: escaped += text[i];
		}
	}
	return escaped;
}

static std::string unescape(const std::string& text)
{
	std::string plain;
	for (size_t i = 0; i < text.size(); i++)
	{
		if (text[i] != '\\' || i + 1 == text.size())
		{
			plain += text[i];
			continue;
		}

		i++;
		switch (text[i])
		{
			case 't': plain += '\t'; break;
			case 'n': plain += '\n'; break;
			case 'r': plain += '\r'; break;
			default: plain += text[i];
		}
	}
	return plain;
}

std::string formatGameReport(const GameReport& report)
{
	char szSeverity[16];
	snprintf(szSeverity, sizeof(szSeverity), "%u", knownSeverity(report.severity));
	std::string line = std::string(szSeverity) + "\t" + escape(report.plugin) + "\t" + escape(report.message);
	if (report.process)
	{
		char szProcess[16];
		snprintf(szProcess, sizeof(szProcess), "\t%u", report.process);
		line += szProcess;
	}
	return line + "\n";
}

std::vector<GameReport> parseGameReports(const std::string& text)
{
	std::vector<GameReport> reports;
	for (size_t start = 0; start < text.size();)
	{
		size_t end = text.find('\n', start);
		if (end == std::string::npos)
			end = text.size();
		std::string line = text.substr(start, end - start);
		start = end + 1;
		if (!line.empty() && line[line.size() - 1] == '\r')
			line.erase(line.size() - 1);

		const size_t first = line.find('\t');
		const size_t second = first == std::string::npos ? first : line.find('\t', first + 1);
		if (second == std::string::npos || first == 0 || line.find_first_not_of("0123456789") != first)
			continue;

		GameReport report;
		report.severity = knownSeverity((unsigned int)strtoul(line.substr(0, first).c_str(), NULL, 10));
		report.plugin = unescape(line.substr(first + 1, second - first - 1));
		// The process, if any, is after the message, which has no tab of its own
		const size_t third = line.find('\t', second + 1);
		report.message = unescape(line.substr(second + 1, third == std::string::npos ? third : third - second - 1));
		if (third != std::string::npos)
			report.process = (unsigned int)strtoul(line.substr(third + 1).c_str(), NULL, 10);
		reports.push_back(report);
	}
	return reports;
}

std::vector<GameReport> readGameReports(const std::string& path)
{
	return parseGameReports(readGameReportFile(path));
}

// The reports of one severity, one on each line as "<plugin's name>: <message>"
static std::string describeReports(const std::vector<GameReport>& reports, unsigned int severity)
{
	std::string description;
	for (size_t i = 0; i < reports.size(); i++)
	{
		if (reports[i].severity != severity)
			continue;
		if (!description.empty())
			description += "\n";
		if (!reports[i].plugin.empty())
			description += reports[i].plugin + ": ";
		description += reports[i].message;
	}
	return description;
}

std::string describeGameErrors(const std::vector<GameReport>& reports)
{
	return describeReports(reports, MPQDRAFT_REPORT_ERROR);
}

std::string describeOwnErrors(const std::vector<GameReport>& reports)
{
	// Each is a text of its own, which may have several lines
	std::string description;
	for (size_t i = 0; i < reports.size(); i++)
	{
		if (reports[i].severity != MPQDRAFT_REPORT_ERROR || !reports[i].plugin.empty())
			continue;
		if (!description.empty())
			description += "\n\n";
		description += reports[i].message;
	}
	return description;
}

std::string describePluginErrors(const std::vector<GameReport>& reports)
{
	std::vector<GameReport> plugins;
	for (size_t i = 0; i < reports.size(); i++)
	{
		if (!reports[i].plugin.empty())
			plugins.push_back(reports[i]);
	}
	return describeGameErrors(plugins);
}

std::string describePluginWarnings(const std::vector<GameReport>& reports)
{
	std::vector<GameReport> plugins;
	for (size_t i = 0; i < reports.size(); i++)
	{
		if (!reports[i].plugin.empty())
			plugins.push_back(reports[i]);
	}
	return describeReports(plugins, MPQDRAFT_REPORT_WARNING);
}

const char* const GAME_NOTE_PATCHED = "#patched";
const char* const GAME_NOTE_STOPPED = "#stopped";

std::string formatGameNote(const char* lpszNote)
{
	return std::string(lpszNote) + "\n";
}

GameOutcome judgeGameReports(const std::string& text)
{
	// A note is a line of its own
	bool bPatched = false, bStopped = false;
	for (size_t start = 0; start < text.size();)
	{
		size_t end = text.find('\n', start);
		if (end == std::string::npos)
			end = text.size();
		std::string line = text.substr(start, end - start);
		start = end + 1;
		if (!line.empty() && line[line.size() - 1] == '\r')
			line.erase(line.size() - 1);

		bPatched = bPatched || line == GAME_NOTE_PATCHED;
		bStopped = bStopped || line == GAME_NOTE_STOPPED;
	}

	const std::vector<GameReport> reports = parseGameReports(text);
	if (!describeOwnErrors(reports).empty())
		return GAME_FAILED;
	// A plugin's error doesn't undo a patch. It's shown either way.
	if (bPatched)
		return GAME_PATCHED;
	if (bStopped)
		return GAME_STOPPED_BY_PLUGIN;
	return describeGameErrors(reports).empty() ? GAME_NOT_PATCHED : GAME_FAILED;
}

std::string readGameReportFile(const std::string& path)
{
	std::string text;
	FILE* pFile = path.empty() ? NULL : fopen(path.c_str(), "rb");
	if (pFile)
	{
		char buffer[4096];
		size_t nRead;
		while ((nRead = fread(buffer, 1, sizeof(buffer), pFile)) > 0)
			text.append(buffer, nRead);
		fclose(pFile);
	}
	return text;
}

const char* gameReportSeverityName(unsigned int severity)
{
	switch (knownSeverity(severity))
	{
		case MPQDRAFT_REPORT_WARNING: return "warning";
		case MPQDRAFT_REPORT_INFO: return "info";
		default: return "error";
	}
}

// As formatGameReportLine, naming the report's process if it's from the game and bProcess is set
static std::string formatReportLine(const GameReport& report, bool bProcess)
{
	std::string line = std::string("[") + gameReportSeverityName(report.severity) + "] ";
	if (!report.plugin.empty())
	{
		line += report.plugin;
		if (bProcess && report.process)
		{
			char szProcess[32];
			snprintf(szProcess, sizeof(szProcess), " (process %u)", report.process);
			line += szProcess;
		}
		line += ": ";
	}

	// Line ends of either kind, and none at the very end
	std::string message = report.message;
	while (!message.empty() && (message[message.size() - 1] == '\n' || message[message.size() - 1] == '\r'))
		message.erase(message.size() - 1);
	for (size_t i = 0; i < message.size(); i++)
	{
		if (message[i] == '\r')
			continue;
		line += message[i];
		if (message[i] == '\n')
			line += "    ";
	}
	return line;
}

std::string formatGameReportLine(const GameReport& report)
{
	return formatReportLine(report, false);
}

std::vector<std::string> formatGameReportLines(const std::vector<GameReport>& reports)
{
	bool bSeveral = false;
	for (size_t i = 0; i < reports.size(); i++)
		bSeveral = bSeveral || reports[i].process > 1;

	std::vector<std::string> lines;
	for (size_t i = 0; i < reports.size(); i++)
		lines.push_back(formatReportLine(reports[i], bSeveral));
	return lines;
}

bool writeGameReportLog(const std::string& path, const std::vector<GameReport>& reports)
{
	FILE* pFile = fopen(path.c_str(), "wb");
	if (!pFile)
		return false;

	bool bWritten = true;
	const std::vector<std::string> lines = formatGameReportLines(reports);
	for (size_t i = 0; i < lines.size(); i++)
	{
		// Windows line ends, so that Notepad shows the lines of a report on lines of their own
		std::string line;
		const std::string text = lines[i] + "\n";
		for (size_t j = 0; j < text.size(); j++)
			line += text[j] == '\n' ? std::string("\r\n") : std::string(1, text[j]);
		bWritten = bWritten && fwrite(line.data(), 1, line.size(), pFile) == line.size();
	}
	return fclose(pFile) == 0 && bWritten;
}

std::string createGameReportFile()
{
	return createTemporaryFile("mqr");
}

std::vector<GameReport> takeGameReports(const std::string& reportFile)
{
	if (reportFile.empty())
		return std::vector<GameReport>();

	const std::vector<GameReport> reports = readGameReports(reportFile);
	deleteFile(reportFile);
	return reports;
}
