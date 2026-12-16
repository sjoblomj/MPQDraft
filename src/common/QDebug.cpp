/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

#include "common/QDebug.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>

// Opening and closing a log isn't thread safe. Writing to it is.
char g_szAppName[MAX_PATH + 1];
char g_szLogFileName[MAX_PATH + 1];

HANDLE g_hLogFile = INVALID_HANDLE_VALUE;

std::string QDebugLogFolder()
{
	char szValue[MAX_PATH + 1];
	const DWORD nLength = GetEnvironmentVariableA("MPQDRAFT_DEBUG_LOG", szValue, sizeof(szValue));
	if (!nLength && GetLastError() == ERROR_ENVVAR_NOT_FOUND)
		return std::string();

	// A folder that's there, or else the temporary folder
	if (nLength && nLength < sizeof(szValue))
	{
		const DWORD dwAttributes = GetFileAttributesA(szValue);
		if (dwAttributes != INVALID_FILE_ATTRIBUTES && (dwAttributes & FILE_ATTRIBUTE_DIRECTORY))
		{
			std::string folder = szValue;
			while (folder.size() > 3 && (folder.back() == '\\' || folder.back() == '/'))
				folder.pop_back();
			return folder;
		}
	}

	char szTempDirPath[MAX_PATH + 1];
	const DWORD nTempDirLength = GetTempPathA(sizeof(szTempDirPath), szTempDirPath);
	if (!nTempDirLength || nTempDirLength >= sizeof(szTempDirPath))
		return std::string();
	std::string folder = szTempDirPath;
	if (folder.size() > 3 && folder.back() == '\\')
		folder.pop_back();
	return folder;
}

BOOL WINAPI QDebugOpenLogFile(LPCSTR lpszAppName, LPSTR lpszFileName, DWORD dwBufferLen)
{
	const std::string folder = QDebugLogFolder();
	return QDebugOpenLogFileIn(folder.c_str(), lpszAppName, lpszFileName, dwBufferLen);
}

BOOL WINAPI QDebugOpenLogFileFn(LPCSTR lpszAppName, LPSTR lpszFileName, DWORD dwBufferLen)
{
	char szTempDirPath[MAX_PATH + 1];
	DWORD nTempDirLength = GetTempPathA(sizeof(szTempDirPath), szTempDirPath);
	if (!nTempDirLength || nTempDirLength >= sizeof(szTempDirPath))
		return FALSE;
	szTempDirPath[nTempDirLength - 1] = '\0';
	return QDebugOpenLogFileIn(szTempDirPath, lpszAppName, lpszFileName, dwBufferLen);
}

BOOL WINAPI QDebugOpenLogFileIn(LPCSTR lpszFolder, LPCSTR lpszAppName, LPSTR lpszFileName, DWORD dwBufferLen)
{
	assert(lpszAppName);
	assert(g_hLogFile == INVALID_HANDLE_VALUE);
	if (!lpszFolder || !lpszFolder[0] || g_hLogFile != INVALID_HANDLE_VALUE)
		return FALSE;

	char szFileName[MAX_PATH + 1];
	SYSTEMTIME time;

	GetLocalTime(&time);

	// The process's ID keeps two processes started at the same moment, such as a launcher and its game, apart
	int nLength = snprintf(szFileName, sizeof(szFileName), "%s\\%s log - %.4d.%.2d.%.2d.%.2d.%.2d.%.2d.%.4d - %lu.txt", lpszFolder, lpszAppName, time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond, time.wMilliseconds, (unsigned long)GetCurrentProcessId());
	if (nLength < 0 || nLength >= MAX_PATH)
		return FALSE;

	// Readable while it's open, as it's wanted most while the game runs or hangs
	HANDLE hLogFile = CreateFileA(szFileName, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
	if (hLogFile == INVALID_HANDLE_VALUE)
		return FALSE;

	// Both fit, as the file name holds the app name
	strcpy(g_szAppName, lpszAppName);
	strcpy(g_szLogFileName, szFileName);

	g_hLogFile = hLogFile;

	if (lpszFileName && dwBufferLen)
	{
		strncpy(lpszFileName, szFileName, dwBufferLen);
		lpszFileName[dwBufferLen - 1] = '\0';
	}

	return TRUE;
}

BOOL WINAPI QDebugCloseLogFileFn()
{
	if (g_hLogFile == INVALID_HANDLE_VALUE)
		return FALSE;

	CloseHandle(g_hLogFile);

	g_hLogFile = INVALID_HANDLE_VALUE;

	return TRUE;
}

BOOL WINAPI QDebugCloseDeleteLogFileFn()
{
	if (g_hLogFile == INVALID_HANDLE_VALUE)
		return FALSE;

	Sleep(50);

	CloseHandle(g_hLogFile);

	g_hLogFile = INVALID_HANDLE_VALUE;

	DeleteFileA(g_szLogFileName);

	return TRUE;
}

BOOL __cdecl QDebugWriteEntryFn(LPCSTR lpszFormat, va_list params)
{
	assert(lpszFormat);

	if (g_hLogFile == INVALID_HANDLE_VALUE)
		return FALSE;

	// "[time] @[thread]: [text]", written with a single WriteFile, so that entries from several threads don't mix.
	// An entry that doesn't fit is cut short, leaving room for the line break.
	char szLogBuffer[4096];
	const int nTextRoom = (int)sizeof(szLogBuffer) - 2;

	SYSTEMTIME time;
	GetLocalTime(&time);

	int nLength = snprintf(szLogBuffer, nTextRoom, "%d:%d:%d.%d @%lu: ", time.wHour, time.wMinute, time.wSecond, time.wMilliseconds, GetCurrentThreadId());
	if (nLength < 0)
		return FALSE;

	int nDataLength = vsnprintf(&szLogBuffer[nLength], nTextRoom - nLength, lpszFormat, params);
	if (nDataLength < 0)
		return FALSE;
	nLength += nDataLength;
	if (nLength > nTextRoom - 1)
		nLength = nTextRoom - 1;	// What snprintf left, without its terminator

	memcpy(&szLogBuffer[nLength], "\r\n", 2);
	DWORD dwStringOffset = nLength + 2;

	DWORD dwBytesWritten;

	return WriteFile(g_hLogFile, szLogBuffer, dwStringOffset, &dwBytesWritten, NULL);
}
