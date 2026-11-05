/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// dummygame.cpp : A stand-in for a game, for testing the patching kernel.
//
// It imports Storm the way a game does, so that the kernel's import table hooks
// apply to it. Each argument is a command, and each result is added to the file
// named by MPQDRAFT_TEST_REPORT as a "key=value" line straight away, so that a
// crash leaves a record of how far it got:
//
//   open:<path>      Opens an archive, keeping the handle for readfrom and close
//   close            Closes the last archive opened
//   read:<name>      Reads a file from whichever archive Storm chooses
//   readfrom:<name>  Reads a file, asking for the last archive opened
//   sleep:<ms>       Waits, to outlast the patcher's check for an early exit
//
// The last line is "finished=1", if it gets that far.

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

extern "C" {
BOOL WINAPI SFileOpenArchive(LPCSTR lpFileName, DWORD dwPriority, DWORD dwFlags, HANDLE* lphMPQ);
BOOL WINAPI SFileCloseArchive(HANDLE hMPQ);
BOOL WINAPI SFileOpenFileEx(HANDLE hMPQ, LPCSTR lpFileName, DWORD dwSearchScope, HANDLE* lphFile);
BOOL WINAPI SFileReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nBytes, LPDWORD lpnBytesRead, LPVOID lpOverlapped);
BOOL WINAPI SFileCloseFile(HANDLE hFile);
}

static void report(const std::string& key, const std::string& value)
{
	const char* lpszPath = getenv("MPQDRAFT_TEST_REPORT");
	if (!lpszPath)
		return;

	FILE* pFile = fopen(lpszPath, "a");
	if (pFile)
	{
		fprintf(pFile, "%s=%s\n", key.c_str(), value.c_str());
		fclose(pFile);
	}
}

static std::string readFile(HANDLE hMPQ, const char* lpszName)
{
	HANDLE hFile = NULL;
	if (!SFileOpenFileEx(hMPQ, lpszName, 0, &hFile))
		return "(none)";

	char szContents[256];
	DWORD nRead = 0;
	SFileReadFile(hFile, szContents, sizeof(szContents) - 1, &nRead, NULL);
	SFileCloseFile(hFile);
	szContents[nRead] = '\0';
	return szContents;
}

int main(int argc, char** argv)
{
	HANDLE hLastMPQ = NULL;

	for (int i = 1; i < argc; i++)
	{
		const std::string command = argv[i];
		const size_t colon = command.find(':');
		const std::string name = command.substr(0, colon);
		const std::string argument = colon == std::string::npos ? "" : command.substr(colon + 1);

		if (name == "open")
			report("open", SFileOpenArchive(argument.c_str(), 1000, 0, &hLastMPQ) ? "1" : "0");
		else if (name == "close")
			report("close", SFileCloseArchive(hLastMPQ) ? "1" : "0");
		else if (name == "read")
			report("read." + argument, readFile(NULL, argument.c_str()));
		else if (name == "readfrom")
			report("readfrom." + argument, readFile(hLastMPQ, argument.c_str()));
		else if (name == "sleep")
			Sleep(atoi(argument.c_str()));
		else
			report("unknown", command);
	}

	report("finished", "1");
	return 0;
}
