/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "GameReports.h"
#include "MPQDraftPlugin.h"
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
	return std::string(szSeverity) + "\t" + escape(report.plugin) + "\t" + escape(report.message) + "\n";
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
		report.message = unescape(line.substr(second + 1));
		reports.push_back(report);
	}
	return reports;
}

std::vector<GameReport> readGameReports(const std::string& path)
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
	return parseGameReports(text);
}

std::string describeGameErrors(const std::vector<GameReport>& reports)
{
	std::string description;
	for (size_t i = 0; i < reports.size(); i++)
	{
		if (reports[i].severity != MPQDRAFT_REPORT_ERROR)
			continue;
		if (!description.empty())
			description += "\n";
		if (!reports[i].plugin.empty())
			description += reports[i].plugin + ": ";
		description += reports[i].message;
	}
	return description;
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

#ifdef _WIN32
typedef BOOL (WINAPI *SetReportFilePtr)(LPCSTR lpszReportFile);

static BOOL setReportFile(HMODULE hPatcherDLL, LPCSTR lpszReportFile)
{
	SetReportFilePtr pfnSetReportFile = hPatcherDLL ? (SetReportFilePtr)GetProcAddress(hPatcherDLL, "MPQDraftSetReportFile") : NULL;
	return pfnSetReportFile && pfnSetReportFile(lpszReportFile);
}

std::string startCollectingGameReports(HMODULE hPatcherDLL)
{
	char szFolder[MAX_PATH] = "", szPath[MAX_PATH] = "";
	const DWORD nLength = GetTempPathA(sizeof(szFolder), szFolder);
	if (!nLength || nLength >= sizeof(szFolder) || !GetTempFileNameA(szFolder, "mqr", 0, szPath))
		return std::string();

	if (!setReportFile(hPatcherDLL, szPath))
	{
		DeleteFileA(szPath);
		return std::string();
	}
	return szPath;
}

std::vector<GameReport> finishCollectingGameReports(HMODULE hPatcherDLL, const std::string& reportFile)
{
	setReportFile(hPatcherDLL, NULL);
	if (reportFile.empty())
		return std::vector<GameReport>();

	const std::vector<GameReport> reports = readGameReports(reportFile);
	DeleteFileA(reportFile.c_str());
	return reports;
}
#endif
