/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testpluginhelped.c : A new-style plugin that imports TestHelper.dll, which it
// ships beside itself and gives as its module 1, as plugins with libraries of
// their own do. Both are built into a folder of their own, so that only being
// looked for beside the plugin finds the helper. In the game, it reports
// "plugin.helper=<value>" to the file named by MPQDRAFT_TEST_REPORT, from the
// helper, "plugin.helperfile=<name>" with the file name of its module 1, and
// "plugin.self=<path>" with its own path.

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "core/MPQDraftPlugin.h"

__declspec(dllimport) int TestHelperValue(void);

static void report(const char *lpszLine)
{
	char szPath[MAX_PATH] = "";
	FILE *pFile;
	if (!GetEnvironmentVariableA("MPQDRAFT_TEST_REPORT", szPath, sizeof(szPath)))
		return;
	pFile = fopen(szPath, "a");
	if (pFile)
	{
		fprintf(pFile, "%s\n", lpszLine);
		fclose(pFile);
	}
}

static HMODULE hThisModule;

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved)
{
	(void)lpReserved;
	if (dwReason == DLL_PROCESS_ATTACH)
		hThisModule = hInstance;
	return TRUE;
}

static BOOL WINAPI InitializePlugin(const MPQDRAFTSERVER2 *lpServer)
{
	char szLine[MPQDRAFT_MAX_PATH_UTF8 + 32], szModule[MPQDRAFT_MAX_PATH_UTF8] = "";
	const char *lpszName;
	sprintf(szLine, "plugin.helper=%d", TestHelperValue());
	report(szLine);
	if (lpServer->GetPluginModule(lpServer, 0, szModule, sizeof(szModule)))
	{
		sprintf(szLine, "plugin.self=%s", szModule);
		report(szLine);
	}
	if (lpServer->GetPluginModule(lpServer, 1, szModule, sizeof(szModule)))
	{
		lpszName = strrchr(szModule, '\\') ? strrchr(szModule, '\\') + 1 : szModule;
		sprintf(szLine, "plugin.helperfile=%s", lpszName);
		report(szLine);
	}
	return TRUE;
}

// The helper, beside the plugin, so that it's packed into SEMPQs
static BOOL WINAPI GetModules(const MPQDRAFTCALL2 *lpCall, MPQDRAFTMODULE2 *lpModules, DWORD nCapacity, LPDWORD lpnModules)
{
	char *lpszSlash;
	*lpnModules = 1;
	if (!lpModules)
		return TRUE;
	if (nCapacity < 1)
	{
		lpCall->Report(lpCall, MPQDRAFT_REPORT_ERROR, "No room for the helper");
		return FALSE;
	}
	lpModules[0].dwModuleID = 1;
	GetModuleFileNameA(hThisModule, lpModules[0].szFileName, sizeof(lpModules[0].szFileName));
	lpszSlash = strrchr(lpModules[0].szFileName, '\\');
	strcpy(lpszSlash ? lpszSlash + 1 : lpModules[0].szFileName, "TestHelper.dll");
	return TRUE;
}

static MPQDRAFTPLUGIN2 Plugin;

__declspec(dllexport) BOOL WINAPI GetMPQDraftPlugin2(const MPQDRAFTHOST2 *lpHost, const MPQDRAFTPLUGIN2 **lppMPQDraftPlugin)
{
	(void)lpHost;
	memset(&Plugin, 0, sizeof(Plugin));
	Plugin.cbSize = sizeof(Plugin);
	Plugin.GetModules = GetModules;
	Plugin.InitializePlugin = InitializePlugin;
	*lppMPQDraftPlugin = &Plugin;
	return TRUE;
}
