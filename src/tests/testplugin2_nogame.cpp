/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testplugin2_nogame.cpp : In place of the game side, for the new-style test
// plugins that the tests never run in a game; see testplugin.h. They have no
// callbacks that only come in the game, whatever the environment asks for, and
// do nothing in InitializePlugin but what every plugin does.

#include "tests/testplugin.h"

void startInGame(const MPQDRAFTSERVER2*)
{
}

void addGameCallbacks(MPQDRAFTPLUGIN2& plugin)
{
	plugin.OnGameExit = NULL;
	plugin.OnMPQChange = NULL;
	plugin.OnGameWindow = NULL;
}
