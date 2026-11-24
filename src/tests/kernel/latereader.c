/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// latereader.c : A DLL the dummy game loads while it runs, as a game might load
// one of its own. It imports Storm, so that the tests can check that hooks
// reach DLLs loaded after they were made.

#include <windows.h>

BOOL WINAPI SFileOpenFileEx(HANDLE hMPQ, LPCSTR lpFileName, DWORD dwSearchScope, HANDLE* lphFile);
BOOL WINAPI SFileReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nBytes, LPDWORD lpnBytesRead, LPVOID lpOverlapped);
BOOL WINAPI SFileCloseFile(HANDLE hFile);
BOOL WINAPI SFileOpenPathAsArchive(HANDLE hParentMPQ, LPCSTR lpszPath, DWORD dwPriority, DWORD dwFlags, HANDLE* lphMPQ);

// Reads a file from whichever archive Storm chooses, as text. Returns FALSE if
// there's no such file.
__declspec(dllexport) BOOL ReadLate(const char* lpszName, char* lpszContents, DWORD nSize)
{
	HANDLE hFile = NULL;
	DWORD nRead = 0;
	if (!SFileOpenFileEx(NULL, lpszName, 0, &hFile))
		return FALSE;

	SFileReadFile(hFile, lpszContents, nSize - 1, &nRead, NULL);
	SFileCloseFile(hFile);
	lpszContents[nRead] = '\0';
	return TRUE;
}

// Opens an archive inside another with SFileOpenPathAsArchive, which this DLL
// imports, as a game whose Storm has the function would
__declspec(dllexport) BOOL OpenPathLate(HANDLE hParentMPQ, const char* lpszPath, HANDLE* lphMPQ)
{
	return SFileOpenPathAsArchive(hParentMPQ, lpszPath, 1000, 0, lphMPQ);
}
