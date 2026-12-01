/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// nostormgame.cpp : A stand-in for a game that doesn't import Storm, for
// testing that plugins still work in it. It adds "finished=1" to the file named
// by MPQDRAFT_TEST_REPORT, as the dummy game does when it gets to the end.
//
// Its one command, readlate:<name>, loads LateReader.dll with LoadLibraryA and
// has it read a file, reporting "readlate.<name>=<contents>", "(none)" if
// there's no such file, or "(no reader)". LateReader.dll imports Storm, so with
// them beside it, this is a game that loads Storm while it runs. Other
// arguments are ignored.

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common/FunctionCast.h"

static void report(const char* lpszKey, const char* lpszValue)
{
	const char* lpszPath = getenv("MPQDRAFT_TEST_REPORT");
	FILE* pFile = lpszPath ? fopen(lpszPath, "a") : NULL;
	if (pFile)
	{
		fprintf(pFile, "%s=%s\n", lpszKey, lpszValue);
		fclose(pFile);
	}
}

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; i++)
	{
		if (strncmp(argv[i], "readlate:", 9))
			continue;

		typedef BOOL (*ReadLatePtr)(const char*, char*, DWORD);
		HMODULE hReader = LoadLibraryA("LateReader.dll");
		ReadLatePtr pfnRead = hReader ? FunctionCast<ReadLatePtr>(GetProcAddress(hReader, "ReadLate")) : NULL;
		char szContents[256] = "";
		char szKey[300];
		snprintf(szKey, sizeof(szKey), "readlate.%s", argv[i] + 9);
		report(szKey, !pfnRead ? "(no reader)" : pfnRead(argv[i] + 9, szContents, sizeof(szContents)) ? szContents : "(none)");
	}

	report("finished", "1");
	return 0;
}
