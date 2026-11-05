/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testplugin.cpp : A plugin for the unit tests, which can misbehave on request.
//
// MPQDRAFT_TEST_MODULES says how many modules GetModules reports when asked for
// the count, and how many it then returns, as "count,returned". Without it, the
// plugin has no modules. MPQDRAFT_TEST_UNTERMINATED makes it fill the file names
// without ending them. When it's initialized in a game, it adds a line to the
// file named by MPQDRAFT_TEST_REPORT.

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "core/MPQDraftPlugin.h"

static const DWORD TEST_PLUGIN_ID = 0x54455354;

static void getModuleCounts(DWORD& count, DWORD& returned)
{
	char szValue[64] = "";
	unsigned long first = 0, second = 0;
	if (GetEnvironmentVariableA("MPQDRAFT_TEST_MODULES", szValue, sizeof(szValue)))
		sscanf(szValue, "%lu,%lu", &first, &second);
	count = first;
	returned = second;
}

class TestPlugin : public IMPQDraftPlugin
{
public:
	BOOL WINAPI Identify(LPDWORD lpdwPluginID) override { *lpdwPluginID = TEST_PLUGIN_ID; return TRUE; }
	BOOL WINAPI GetPluginName(LPSTR lpszPluginName, DWORD nNameBufferLength) override
	{
		strncpy(lpszPluginName, "Test plugin", nNameBufferLength);
		return TRUE;
	}
	BOOL WINAPI CanPatchExecutable(LPCSTR) override { return TRUE; }
	BOOL WINAPI Configure(HWND) override { return TRUE; }
	BOOL WINAPI ReadyForPatch() override { return TRUE; }
	BOOL WINAPI InitializePlugin(IMPQDraftServer*) override
	{
		char szPath[MAX_PATH] = "";
		if (GetEnvironmentVariableA("MPQDRAFT_TEST_REPORT", szPath, sizeof(szPath)))
		{
			FILE* pFile = fopen(szPath, "a");
			if (pFile)
			{
				fputs("plugin.initialized=1\n", pFile);
				fclose(pFile);
			}
		}
		return TRUE;
	}
	BOOL WINAPI TerminatePlugin() override { return TRUE; }

	BOOL WINAPI GetModules(MPQDRAFTPLUGINMODULE* lpModules, LPDWORD lpnNumModules) override
	{
		DWORD count, returned;
		getModuleCounts(count, returned);

		if (!lpModules)
		{
			*lpnNumModules = count;
			return TRUE;
		}

		const bool bUnterminated = GetEnvironmentVariableA("MPQDRAFT_TEST_UNTERMINATED", NULL, 0) != 0;
		for (DWORD i = 0; i < returned; i++)
		{
			lpModules[i].dwComponentID = 0;
			lpModules[i].dwModuleID = i + 1;
			lpModules[i].bExecute = FALSE;
			if (bUnterminated)
				memset(lpModules[i].szModuleFileName, 'x', sizeof(lpModules[i].szModuleFileName));
			else
				sprintf(lpModules[i].szModuleFileName, "module%lu.dat", (unsigned long)i + 1);
		}

		*lpnNumModules = returned;
		return TRUE;
	}
};

static TestPlugin g_plugin;

extern "C" BOOL WINAPI TestPluginEntry(IMPQDraftPlugin** lppMPQDraftPlugin)
{
	*lppMPQDraftPlugin = &g_plugin;
	return TRUE;
}
