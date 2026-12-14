/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// fuzz_gamereports.cpp : The file of reports a game leaves for MPQDraft

#include "fuzz.h"

#include "core/GameReports.h"
#include "core/MPQDraftPlugin.h"

#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	const std::string text = fuzzText(data, size);
	const std::vector<GameReport> reports = parseGameReports(text);
	describeGameErrors(reports);
	describeOwnErrors(reports);
	describePluginErrors(reports);
	judgeGameReports(text);
	FUZZ_CHECK(formatGameReportLines(reports).size() == reports.size());

	// Each report read is read the same once written again
	for (const GameReport &report : reports)
	{
		FUZZ_CHECK(report.severity == MPQDRAFT_REPORT_ERROR || report.severity == MPQDRAFT_REPORT_WARNING
			|| report.severity == MPQDRAFT_REPORT_INFO);
		const std::vector<GameReport> again = parseGameReports(formatGameReport(report));
		FUZZ_CHECK(again.size() == 1);
		FUZZ_CHECK(again[0].severity == report.severity && again[0].plugin == report.plugin && again[0].message == report.message
			&& again[0].process == report.process);
	}
	return 0;
}
