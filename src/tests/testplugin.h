/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testplugin.h : What the parts of the test plugins share.
//
// The test plugins misbehave on request, through environment variables, which
// each file describes for what it does. They're built from these parts, each
// with only the ones it needs (see CMakeLists.txt):
//
//   testplugin_common.cpp      Reporting, crashing on request, modules, and
//                              what both kinds do when they start in a game
//   testplugin_old.cpp         The old-style plugin: TestPlugin
//   testplugin2.cpp            The new-style plugin outside the game: its
//                              entry, CheckReady, PrepareGame and the like
//   testplugin2_game.cpp       The new-style plugin in the game: its server,
//                              the open MPQs, and being told of MPQs, windows
//                              and the game exiting
//   testplugin2_hooks.cpp      Hooks made through the server
//   testplugin2_interfaces.cpp Interfaces plugins provide for each other
//   testplugin2_nogame.cpp     In place of the last three, for the new-style
//                              plugins that the tests never run in a game
//
// When it's initialized in a game, every plugin adds "plugin.initialized=1" to
// the file named by MPQDRAFT_TEST_REPORT, where all of them report.

#pragma once

#include <windows.h>
#include <string>
#include "core/MPQDraftPlugin.h"

// --- testplugin_common.cpp ---------------------------------------------------

// Whether the environment variable is set
bool isSet(const char* lpszName);

// Adds a line to the file MPQDRAFT_TEST_REPORT names
void report(const char* lpszLine);

// Whether MPQDRAFT_TEST_CRASH names this call, and crashing if so
bool crashesIn(const char* lpszCall);
void crashIfAskedIn(const char* lpszCall);

// MPQDRAFT_TEST_MODULES's two numbers
void getModuleCounts(DWORD& count, DWORD& returned);

// The letter MPQDRAFT_TEST_TEXT asks for, in UTF-8 or code page 1252
const char* testLetter(bool bUtf8);

void reportModulesThread();

// A path's file name, and the plugin's own
const char* fileNameOf(const char* lpszPath);
std::string ownFileName();

// Reading a file and opening an archive through Storm, as a game would
void readThroughStorm(const char* lpszName, char* lpszContents, DWORD nSize);
bool openAndCloseThroughStorm(const char* lpszArchive);

// The thread the plugin was initialized on
extern DWORD g_dwInitThreadID;

// What both kinds of plugin do when they're initialized in a game
BOOL initialize();

// --- testplugin2.cpp ---------------------------------------------------------

// Lists the plugins as "<id>:<name>:<version>|...", and the settings as
// "<name>=<value>|...", with a file setting's contents in place of its path if
// asked to, or "(missing <path>)"
std::string pluginList(const MPQDRAFTPLUGININFO2* lpPlugins, DWORD nPlugins, DWORD cbPluginInfo);
std::string settingList(const MPQDRAFTSETTING2* lpSettings, DWORD nSettings, DWORD cbSetting, bool bFileContents);

// --- testplugin2_game.cpp, or testplugin2_nogame.cpp ---------------------------

// What the new-style plugin does in InitializePlugin before initialize()
void startInGame(const MPQDRAFTSERVER2* lpServer);

// Fills in the callbacks that only come in the game, as the environment asks
void addGameCallbacks(MPQDRAFTPLUGIN2& plugin);

// --- testplugin2_game.cpp ----------------------------------------------------

// The server from InitializePlugin, which stays valid while the game runs
extern const MPQDRAFTSERVER2* g_lpServer;

// --- testplugin2_hooks.cpp ---------------------------------------------------

// Whether MPQDRAFT_TEST_HOOK names this hook
bool hooks(const char* lpszWhat);
void makeHooks();
void makeOpenFileHook();

// --- testplugin2_interfaces.cpp ----------------------------------------------

void useInterfaces();
void askForInterface(const char* lpszKey);
