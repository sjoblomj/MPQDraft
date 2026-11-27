/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// exitcloser.c : A DLL the dummy game imports, as a game imports DLLs of its
// own. It's loaded before MPQDraft's DLL, so it's unloaded after it when the
// game exits. When asked, it then closes an archive and opens another, as a
// game's DLL might while it's unloaded, and reports "exitclose" and
// "exitopen" as the dummy game does. It can also read a file then, which it
// reports as "exitread.<name>=<contents>".
//
// It calls the Storm functions the game gives it, which go through the game's
// imports, and so through MPQDraft's hooks, rather than importing Storm
// itself, so the game can also be run with a Storm of another name.

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

typedef BOOL (WINAPI *CloseArchivePtr)(HANDLE hMPQ);
typedef BOOL (WINAPI *OpenArchivePtr)(LPCSTR lpFileName, DWORD dwPriority, DWORD dwFlags, HANDLE* lphMPQ);

static CloseArchivePtr pfnClose = NULL;
static OpenArchivePtr pfnOpen = NULL;
static HANDLE hArchive = NULL;
static char szOpenPath[MAX_PATH] = "";

static void report(const char* lpszKey, BOOL bResult)
{
	const char* lpszPath = getenv("MPQDRAFT_TEST_REPORT");
	FILE* pFile = lpszPath ? fopen(lpszPath, "a") : NULL;
	if (pFile)
	{
		fprintf(pFile, "%s=%d\n", lpszKey, bResult ? 1 : 0);
		fclose(pFile);
	}
}

typedef const char* (*ReadPtr)(const char* lpszName);
static ReadPtr pfnRead = NULL;
static char szReadName[MAX_PATH] = "";

// Reads lpszName with pfnReadFile when the game exits
__declspec(dllexport) void ArmExitReader(ReadPtr pfnReadFile, const char* lpszName)
{
	pfnRead = pfnReadFile;
	lstrcpynA(szReadName, lpszName, sizeof(szReadName));
}

// Closes hMPQ, then opens lpszOpenPath, when the game exits
__declspec(dllexport) void ArmExitCloser(CloseArchivePtr pfnCloseArchive, OpenArchivePtr pfnOpenArchive, HANDLE hMPQ, const char* lpszOpenPath)
{
	pfnClose = pfnCloseArchive;
	pfnOpen = pfnOpenArchive;
	hArchive = hMPQ;
	lstrcpynA(szOpenPath, lpszOpenPath, sizeof(szOpenPath));
}

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved)
{
	(void)hInstance;
	if (dwReason == DLL_PROCESS_DETACH && lpReserved && pfnRead)
	{
		const char* lpszPath = getenv("MPQDRAFT_TEST_REPORT");
		FILE* pFile = lpszPath ? fopen(lpszPath, "a") : NULL;
		if (pFile)
		{
			fprintf(pFile, "exitread.%s=%s\n", szReadName, pfnRead(szReadName));
			fclose(pFile);
		}
	}
	if (dwReason == DLL_PROCESS_DETACH && lpReserved && pfnClose)
	{
		HANDLE hOpened = NULL;
		report("exitclose", pfnClose(hArchive));
		report("exitopen", pfnOpen(szOpenPath, 1000, 0, &hOpened));
	}
	return TRUE;
}
