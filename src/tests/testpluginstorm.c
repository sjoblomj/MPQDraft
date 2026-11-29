/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testpluginstorm.c : A new-style plugin that imports Storm, so that loading it
// brings Storm into a game that didn't have it. It's built beside the game
// without Storm that loads it late, and the fake Storm. In the game, it reports
// to the file named by MPQDRAFT_TEST_REPORT "plugin.storm.open=<n>", the number
// of MPQs open as it starts, and "plugin.storm.read=<text>", patch.txt as Storm
// reads it, or "(none)".

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "core/MPQDraftPlugin.h"

BOOL WINAPI SFileOpenFileEx(HANDLE hMPQ, LPCSTR lpFileName, DWORD dwSearchScope, HANDLE* lphFile);
BOOL WINAPI SFileReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nBytes, LPDWORD lpnBytesRead, LPVOID lpOverlapped);
BOOL WINAPI SFileCloseFile(HANDLE hFile);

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

static BOOL WINAPI InitializePlugin(const MPQDRAFTSERVER2 *lpServer)
{
	char szLine[300], szContents[256] = "(none)";
	DWORD nOpen = 0, nRead = 0;
	HANDLE hFile = NULL;

	lpServer->GetOpenMPQs(lpServer, NULL, sizeof(MPQDRAFTMPQINFO2), 0, &nOpen);
	sprintf(szLine, "plugin.storm.open=%lu", (unsigned long)nOpen);
	report(szLine);

	if (SFileOpenFileEx(NULL, "patch.txt", 0, &hFile))
	{
		SFileReadFile(hFile, szContents, sizeof(szContents) - 1, &nRead, NULL);
		SFileCloseFile(hFile);
		szContents[nRead] = '\0';
	}
	sprintf(szLine, "plugin.storm.read=%s", szContents);
	report(szLine);
	return TRUE;
}

static MPQDRAFTPLUGIN2 Plugin;

__declspec(dllexport) BOOL WINAPI GetMPQDraftPlugin2(const MPQDRAFTHOST2 *lpHost, const MPQDRAFTPLUGIN2 **lppMPQDraftPlugin)
{
	(void)lpHost;
	memset(&Plugin, 0, sizeof(Plugin));
	Plugin.cbSize = sizeof(Plugin);
	Plugin.InitializePlugin = InitializePlugin;
	*lppMPQDraftPlugin = &Plugin;
	return TRUE;
}
