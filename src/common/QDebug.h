/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

// Prevent this header from being included multiple times
#ifndef MPQDRAFT_QDEBUG_H
#define MPQDRAFT_QDEBUG_H

#include <windows.h>

#include <string>

// The debug log: what a developer reads to see what MPQDraft did, which is
// different from what the user is told (see core/GameReports.h). It's off
// unless MPQDRAFT_DEBUG_LOG is set, or the command line's --debug-log, in
// every build, so a user whose game won't patch can send the log of the very
// program that failed. Whoever starts the game passes the folder on in the
// patch request, so the game's processes write their logs there too.

// Functions used internally. Ignore these.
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

/*
	* QDebugWriteEntry *
	Writes a log entry to the currently open log. Entry will be on a line of its own, and will have a time and date stamp. Log entries use sprintf, so any sprintf format specification is valid. Does nothing if a log file is not open.
*/
inline void QDebugWriteEntry(LPCSTR lpszFormat, ...) QDEBUG_PRINTF_FORMAT(1, 2);
inline void QDebugWriteEntry(LPCSTR lpszFormat, ...)
{
	if (!QDebugIsLogging())
		return;

	// Simply call the real writing function with the parameter list
	va_list params;
	va_start(params, lpszFormat);

	QDebugWriteEntryFn(lpszFormat, params);
	va_end(params);
}

/*
	* QDebugLogFolder *
	The folder logs are written to, as MPQDRAFT_DEBUG_LOG has it, in the system code page: the folder it names, or the temporary folder, without its final backslash, if it's set to anything that isn't a folder, such as "1". Empty if it isn't set, when there's no log.
*/
std::string QDebugLogFolder();

/*
	* QDebugOpenLogFileIn *
	Opens a log file to be used throughout the program to log various events throughout execution, in the folder given. The file name will be chosen by the function, and will be of the form "[app name] log - [date].[time].txt". Only one log file may be open at a time, and QDebugOpenLogFileIn will assert if this is not the case.
	If the folder is empty, or the file cannot be opened, it returns FALSE. The other QDebug functions will fail, but these can be ignored; the program simply will not perform logging.
*/
BOOL WINAPI QDebugOpenLogFileIn(IN LPCSTR lpszFolder, IN LPCSTR lpszAppName, OUT OPTIONAL LPSTR lpszFileName, IN OPTIONAL DWORD dwBufferLen);

/*
	* QDebugOpenLogFile *
	As QDebugOpenLogFileIn, in QDebugLogFolder: only if the log is turned on.
*/
BOOL WINAPI QDebugOpenLogFile(
	// The program name to use in the log filename. Should not exceed MAX_PATH chars.
	IN LPCSTR lpszAppName,
	// A buffer to receive the path of the log file created. Should be at least MAX_PATH chars.
	OUT OPTIONAL LPSTR lpszFileName,
	// The length of lpszFileName
	IN OPTIONAL DWORD dwBufferLen
);

/*
	* QDebugCloseLogFile *
	Closes the log file opened previously with QDebugOpenLogFile. Fails if there is no log file open.
*/
#define QDebugCloseLogFile() QDebugCloseLogFileFn()

/*
	* QDebugCloseDeleteLogFile *
	Closes the open log file and deletes it. This function could be used when log files should only be left when a problem occurs. Fails if there is no log file open.
*/
#define QDebugCloseDeleteLogFile() QDebugCloseDeleteLogFileFn()

#endif // #ifndef MPQDRAFT_QDEBUG_H