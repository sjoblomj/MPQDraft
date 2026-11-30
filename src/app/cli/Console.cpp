/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/cli/Console.h"
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string>
#include "common/QDebug.h"

// The terminal's code page before it was changed, or 0 if it wasn't
static UINT nOriginalCodePage = 0;
static bool bAttached = false;

// Whether one of the standard handles leads somewhere already, such as to a file or a pipe
static bool isSentSomewhere(DWORD nStdHandle)
{
	const HANDLE hStream = GetStdHandle(nStdHandle);
	return hStream && hStream != INVALID_HANDLE_VALUE && GetFileType(hStream) != FILE_TYPE_UNKNOWN;
}

void attachToParentConsole()
{
	const bool bOutputSent = isSentSomewhere(STD_OUTPUT_HANDLE), bErrorsSent = isSentSomewhere(STD_ERROR_HANDLE);
	if ((bOutputSent && bErrorsSent) || !AttachConsole(ATTACH_PARENT_PROCESS))
		return;
	bAttached = true;

	// Unbuffered, so that what's printed is there even if the game then crashes MPQDraft
	if (!bOutputSent && freopen("CONOUT$", "w", stdout))
		setvbuf(stdout, NULL, _IONBF, 0);
	if (!bErrorsSent && freopen("CONOUT$", "w", stderr))
		setvbuf(stderr, NULL, _IONBF, 0);

	// Terminals mostly use another code page than the rest of Windows, which would garble letters outside English
	nOriginalCodePage = GetConsoleOutputCP();
	if (nOriginalCodePage == GetACP() || !SetConsoleOutputCP(GetACP()))
		nOriginalCodePage = 0;

	// The prompt is already on this line, as the terminal didn't wait
	if (!bOutputSent)
		printf("\n");
}

// What was printed where nobody sees it: MPQDraft wasn't started from a terminal, as from a shortcut, and its output wasn't sent anywhere either
static std::string unseenOutput;

void detachFromParentConsole(int nExitCode)
{
	// A command that failed says why in a message box, rather than not at all
	if (nExitCode != 0 && !unseenOutput.empty())
		MessageBoxA(NULL, unseenOutput.c_str(), "MPQDraft", MB_OK | MB_ICONEXCLAMATION);
	unseenOutput.clear();

	if (!bAttached)
		return;

	fflush(stdout);
	fflush(stderr);
	if (nOriginalCodePage)
		SetConsoleOutputCP(nOriginalCodePage);
	nOriginalCodePage = 0;
	bAttached = false;
	FreeConsole();
}

// Prints the text, keeps it if nobody would see it, and writes it to the debug log, a line to an entry
static void printText(const std::string &text, FILE *pStream, DWORD nStdHandle)
{
	fputs(text.c_str(), pStream);
	if (!bAttached && !isSentSomewhere(nStdHandle))
		unseenOutput += text;

	if (!QDebugIsLogging())
		return;
	// The log's entries have room for so much, so a longer line goes in several
	const size_t nMaxEntry = 2000;
	size_t start = 0;
	while (start < text.size())
	{
		size_t end = text.find('\n', start);
		if (end == std::string::npos)
			end = text.size();
		for (size_t piece = start; piece < end; piece += nMaxEntry)
			QDebugWriteEntry("%s", text.substr(piece, end - piece < nMaxEntry ? end - piece : nMaxEntry).c_str());
		start = end + 1;
	}
}

static std::string formatText(const char *lpszFormat, va_list params)
{
	va_list copy;
	va_copy(copy, params);
	char szText[4096];
	const int nLength = vsnprintf(szText, sizeof(szText), lpszFormat, copy);
	va_end(copy);
	if (nLength < 0)
		return std::string();
	if ((size_t)nLength < sizeof(szText))
		return std::string(szText, nLength);

	// Longer than the buffer, it's printed whole all the same
	std::string text(nLength + 1, '\0');
	vsnprintf(&text[0], text.size(), lpszFormat, params);
	text.resize(nLength);
	return text;
}

void cliPrint(const char* lpszFormat, ...)
{
	va_list params;
	va_start(params, lpszFormat);
	const std::string text = formatText(lpszFormat, params);
	va_end(params);
	printText(text, stdout, STD_OUTPUT_HANDLE);
}

void cliPrintError(const char* lpszFormat, ...)
{
	va_list params;
	va_start(params, lpszFormat);
	const std::string text = formatText(lpszFormat, params);
	va_end(params);
	printText(text, stderr, STD_ERROR_HANDLE);
}
