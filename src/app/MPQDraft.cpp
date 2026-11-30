/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// MPQDraft.cpp : Main entry point for MPQDraft
//
// This file contains the main entry point that dispatches to either:
// - CLI mode (when command line arguments are provided)
// - GUI mode (when no arguments are provided), unless MPQDraft is built
//   without Qt, with MPQDRAFT_NO_GUI

#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <vector>
#include <string>
#include "common/QResource.h"
#include "app/cli/main_cli.h"
#include "app/cli/CommandParser.h"
#include "app/cli/Console.h"
#ifndef MPQDRAFT_NO_GUI
#include "app/gui/main_gui.h"
#endif

/////////////////////////////////////////////////////////////////////////////
// Convert Windows command line to argc/argv format
// Uses CommandLineToArgvW for proper handling of quotes and escapes

static void getArgcArgv(int& argc, std::vector<std::string>& argStorage, std::vector<char*>& argv)
{
	// Get the full command line (including program name)
	LPWSTR cmdLine = GetCommandLineW();

	// Parse into wide string array
	int wargc = 0;
	LPWSTR* wargv = CommandLineToArgvW(cmdLine, &wargc);

	if (wargv == nullptr)
	{
		// Fallback: just program name
		argc = 1;
		argStorage.push_back("MPQDraft");
		argv.push_back(&argStorage[0][0]);
		argv.push_back(nullptr);
		return;
	}

	// Convert wide strings to UTF-8
	argc = wargc;
	argStorage.reserve(wargc);
	argv.reserve(wargc + 1);

	for (int i = 0; i < wargc; i++)
	{
		// Get required buffer size
		int size = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
		if (size > 0)
		{
			std::string arg(size - 1, '\0');  // size includes null terminator
			WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, &arg[0], size, nullptr, nullptr);
			argStorage.push_back(std::move(arg));
		}
		else
		{
			argStorage.push_back("");
		}
	}

	// Build argv array pointing to the strings
	for (auto& arg : argStorage)
	{
		argv.push_back(&arg[0]);
	}
	argv.push_back(nullptr);

	LocalFree(wargv);
}

/////////////////////////////////////////////////////////////////////////////
// Main entry point

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
	(void)hInstance;
	(void)hPrevInstance;
	(void)lpCmdLine;
	(void)nCmdShow;

	// Initialize QResource system (needed for both CLI and GUI)
	QResourceInitialize();
	// Such as the patcher DLL, if a program the game started was still running when an earlier run ended
	DeleteLeftoverTemporaryFiles();

	// Convert command line to argc/argv
	int argc;
	std::vector<std::string> argStorage;
	std::vector<char*> argv;
	getArgcArgv(argc, argStorage, argv);

	int result;

	// Only a command or an option means the command line. Anything else, such
	// as a file dropped on the exe, opens the GUI.
	if (CommandParser::IsCommandLine(argc, argv.data()))
	{
		// CLI mode - run command line interface, with its output in the terminal it was started from
		attachToParentConsole();
		result = runCli(argc, argv.data());
		detachFromParentConsole(result);
	}
	else
	{
#ifdef MPQDRAFT_NO_GUI
		// Built without Qt, so there's only the command line
		attachToParentConsole();
		cliPrint("This MPQDraft has no windows, only its command line. Run it with --help to see how.\n");
		result = 1;
		detachFromParentConsole(result);
#else
		// GUI mode - run Qt GUI
		result = runQtGui(argc, argv.data());
#endif
	}

	// Clean up
	DeleteTemporaryFiles();
	QResourceDestroy();

	return result;
}
