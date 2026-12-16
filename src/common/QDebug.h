/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

#ifndef MPQDRAFT_QDEBUG_H
#define MPQDRAFT_QDEBUG_H

#include <windows.h>

#include <string>

// The debug log: what a developer reads to see what MPQDraft did, which is
// different from what the user is told (see core/GameReports.h). It's off
// unless MPQDRAFT_DEBUG_LOG is set, or the command line's --debug-log. It's in
// every build, so a user whose game won't patch can send the log of the very
// program that failed. Whoever starts the game passes the folder on in the
// patch request, so the game's processes write their logs there too.

BOOL WINAPI QDebugOpenLogFileFn(LPCSTR lpszAppName, LPSTR lpszFileName, DWORD dwBufferLen);
BOOL WINAPI QDebugCloseLogFileFn();

BOOL WINAPI QDebugCloseDeleteLogFileFn();

BOOL __cdecl QDebugWriteEntryFn(LPCSTR lpszFormat, va_list params);

// The log file, or INVALID_HANDLE_VALUE if none is open
extern HANDLE g_hLogFile;

// Lets the compiler check the arguments against the format, as for printf
#ifdef __GNUC__
#define QDEBUG_PRINTF_FORMAT(nFormat, nFirstArg) __attribute__((format(printf, nFormat, nFirstArg)))
#else
#define QDEBUG_PRINTF_FORMAT(nFormat, nFirstArg)
#endif

// Whether a log is open, which is all an entry costs when it isn't
inline bool QDebugIsLogging()
{
	return g_hLogFile != INVALID_HANDLE_VALUE;
}

// Writes a line to the log, if one is open, with the time and the thread. Takes printf's formats.
inline void QDebugWriteEntry(LPCSTR lpszFormat, ...) QDEBUG_PRINTF_FORMAT(1, 2);
inline void QDebugWriteEntry(LPCSTR lpszFormat, ...)
{
	if (!QDebugIsLogging())
		return;

	va_list params;
	va_start(params, lpszFormat);

	QDebugWriteEntryFn(lpszFormat, params);
	va_end(params);
}

// The folder logs are written to, as MPQDRAFT_DEBUG_LOG has it, in the system code page: the folder it names, or the temporary folder, without its final backslash, if it's set to anything that isn't a folder, such as "1". Empty if it isn't set, when there's no log.
std::string QDebugLogFolder();

// Opens the log, in the folder given, as "[app name] log - [date].[time].txt". Only one may be open at a time. If the folder is empty, or the file can't be opened, it returns FALSE, which the caller can ignore, as nothing is then logged.
BOOL WINAPI QDebugOpenLogFileIn(IN LPCSTR lpszFolder, IN LPCSTR lpszAppName, OUT OPTIONAL LPSTR lpszFileName, IN OPTIONAL DWORD dwBufferLen);

// As QDebugOpenLogFileIn, in QDebugLogFolder: only if the log is turned on
BOOL WINAPI QDebugOpenLogFile(
	// For the log's file name. At most MAX_PATH chars.
	IN LPCSTR lpszAppName,
	// Receives the log's path. At least MAX_PATH chars.
	OUT OPTIONAL LPSTR lpszFileName,
	IN OPTIONAL DWORD dwBufferLen
);

// FALSE if no log is open
#define QDebugCloseLogFile() QDebugCloseLogFileFn()

// Closes the log and deletes it, such as when nothing went wrong
#define QDebugCloseDeleteLogFile() QDebugCloseDeleteLogFileFn()

#endif