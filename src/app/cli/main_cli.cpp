/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// main_cli.cpp : CLI entry point logic

#include "app/cli/main_cli.h"
#include "app/cli/Console.h"
#include <windows.h>
#include <stdio.h>
#include "common/QDebug.h"
#include "common/QResource.h"
#include "app/cli/MPQDraftCLI.h"
#include "app/cli/CommandParser.h"
#include "version.h"
#include "core/TextEncoding.h"

/////////////////////////////////////////////////////////////////////////////
// CLI entry point - called from main entry point

int runCli(int argc, char** argv)
{
	// Parse command line
	CommandParser cmdParser;
	bool parseStatus = cmdParser.ParseCommandLine(argc, argv);

	// Handle help/version/list-games - these print messages and exit
	// The parser's messages are UTF-8, as the arguments they may quote are
	if (cmdParser.IsHelpRequested() || cmdParser.IsVersionRequested() ||
	    cmdParser.GetCommandType() == CommandType::ListGames)
	{
		cliPrint("%s\n", utf8ToAnsiLossy(cmdParser.GetMessage()).c_str());
		return 0;
	}

	// Handle parse errors, which go to standard error, as the command's own do
	if (!parseStatus)
	{
		cliPrintError("%s\n", utf8ToAnsiLossy(cmdParser.GetMessage()).c_str());
		return 1;
	}

	// The debug log, turned on with --debug-log or MPQDRAFT_DEBUG_LOG. The game that's started
	// gets the same folder, and so does anything else that looks for it in the environment.
	if (!cmdParser.GetDebugLogFolder().empty())
		SetEnvironmentVariableA("MPQDRAFT_DEBUG_LOG", cmdParser.GetDebugLogFolder().c_str());
	QDebugOpenLogFile("MPQDraft", NULL, 0);
	struct LogCloser
	{
		~LogCloser() { QDebugCloseLogFile(); }
	} closeLog;
	QDebugWriteEntry("MPQDraft's command line, version %s", MPQDRAFT_VERSION);

	// Handle commands
	switch (cmdParser.GetCommandType())
	{
		case CommandType::Patch:
		{
			const PatchCommand& cmd = cmdParser.GetPatchCommand();

			// Create CLI handler and execute
			CMPQDraftCLI cli;
			BOOL bSuccess = cli.ExecutePatch(cmd);
			return bSuccess ? 0 : 1;
		}

		case CommandType::SEMPQ:
		{
			const SEMPQCommand& cmd = cmdParser.GetSEMPQCommand();

			// Create CLI handler and execute
			CMPQDraftCLI cli;
			BOOL bSuccess = cli.ExecuteSEMPQ(cmd);
			return bSuccess ? 0 : 1;
		}

		case CommandType::None:
		case CommandType::ListGames:
		default:
			// Should not reach here
			cliPrintError("No command specified. Use --help for usage information.\n");
			return 1;
	}
}
