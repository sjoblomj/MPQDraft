/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testplugin_old.cpp : TestPlugin.dll, an old-style plugin exporting
// GetMPQDraftPlugin, named "Test plugin"; see testplugin.h.
//
// MPQDRAFT_TEST_COUNT_FAILS makes GetModules fail when asked for the count.
// MPQDRAFT_TEST_UNTERMINATED makes it fill the file names without ending them.
// MPQDRAFT_TEST_MODULE_ID_ZERO gives its first module the ID 0, which is the
// plugin's own. MPQDRAFT_TEST_SAME_MODULE_IDS gives all its modules the ID 1,
// and MPQDRAFT_TEST_SAME_MODULE_FILES gives them all the first one's file
// name. MPQDRAFT_TEST_EXECUTE_MODULES marks them to be run.
//
// MPQDRAFT_TEST_CANT_PATCH makes CanPatchExecutable return FALSE, and
// MPQDRAFT_TEST_NOT_READY makes ReadyForPatch return FALSE.
//
// GetModules reports "plugin.modules.beforeready=1" if it's asked before
// ReadyForPatch has been, which MPQDraftPlugin.h says doesn't happen.
//
// Its TerminatePlugin reports "plugin.terminated=1", which should never happen.

#include <stdio.h>
#include <string.h>
#include "tests/testplugin.h"

static const DWORD TEST_PLUGIN_ID = 0x54455354;

static bool bReady = false;

static BOOL getModules(MPQDRAFTPLUGINMODULE* lpModules, LPDWORD lpnNumModules)
{
	reportModulesThread();
	if (!bReady)
		report("plugin.modules.beforeready=1");

	DWORD count, returned;
	getModuleCounts(count, returned);

	if (!lpModules)
	{
		if (isSet("MPQDRAFT_TEST_COUNT_FAILS"))
			return FALSE;
		*lpnNumModules = count;
		return TRUE;
	}

	const bool bUnterminated = isSet("MPQDRAFT_TEST_UNTERMINATED");
	for (DWORD i = 0; i < returned; i++)
	{
		lpModules[i].dwComponentID = 0;
		lpModules[i].dwModuleID = i == 0 && isSet("MPQDRAFT_TEST_MODULE_ID_ZERO") ? 0 : i + 1;
		if (isSet("MPQDRAFT_TEST_SAME_MODULE_IDS"))
			lpModules[i].dwModuleID = 1;
		lpModules[i].bExecute = isSet("MPQDRAFT_TEST_EXECUTE_MODULES") ? TRUE : FALSE;
		if (bUnterminated)
			memset(lpModules[i].szModuleFileName, 'x', sizeof(lpModules[i].szModuleFileName));
		else
			sprintf(lpModules[i].szModuleFileName, "module%lu.dat", isSet("MPQDRAFT_TEST_SAME_MODULE_FILES") ? 1UL : (unsigned long)i + 1);
	}

	*lpnNumModules = returned;
	return TRUE;
}

class TestPlugin : public IMPQDraftPlugin
{
public:
	// Report "plugin.identified=1" and "plugin.named=1", as 2009 only asked these outside the game
	BOOL WINAPI Identify(LPDWORD lpdwPluginID) override
	{
		report("plugin.identified=1");
		*lpdwPluginID = TEST_PLUGIN_ID;
		return TRUE;
	}
	BOOL WINAPI GetPluginName(LPSTR lpszPluginName, DWORD nNameBufferLength) override
	{
		report("plugin.named=1");
		snprintf(lpszPluginName, nNameBufferLength, "Test plugin%s", testLetter(false));
		return TRUE;
	}
	BOOL WINAPI CanPatchExecutable(LPCSTR) override { return isSet("MPQDRAFT_TEST_CANT_PATCH") ? FALSE : TRUE; }
	BOOL WINAPI Configure(HWND) override { return TRUE; }
	BOOL WINAPI ReadyForPatch() override
	{
		bReady = true;
		return isSet("MPQDRAFT_TEST_NOT_READY") ? FALSE : TRUE;
	}
	BOOL WINAPI GetModules(MPQDRAFTPLUGINMODULE* lpModules, LPDWORD lpnNumModules) override { return getModules(lpModules, lpnNumModules); }
	BOOL WINAPI InitializePlugin(IMPQDraftServer*) override { return initialize(); }
	BOOL WINAPI TerminatePlugin() override
	{
		report("plugin.terminated=1");
		return TRUE;
	}
};

static TestPlugin g_plugin;

extern "C" BOOL WINAPI TestPluginEntry(IMPQDraftPlugin** lppMPQDraftPlugin)
{
	crashIfAskedIn("entry");
	*lppMPQDraftPlugin = &g_plugin;
	return TRUE;
}
