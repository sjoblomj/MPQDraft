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

void detachFromParentConsole()
{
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

void cliPrint(const char* lpszFormat, ...)
{
	va_list params;
	va_start(params, lpszFormat);
	char szText[4096];
	const int nLength = vsnprintf(szText, sizeof(szText), lpszFormat, params);
	va_end(params);
	if (nLength < 0)
		return;

	// Longer than the buffer, it's printed whole all the same
	if ((size_t)nLength >= sizeof(szText))
	{
		std::string text(nLength + 1, '\0');
		va_start(params, lpszFormat);
		vsnprintf(&text[0], text.size(), lpszFormat, params);
		va_end(params);
		fputs(text.c_str(), stdout);
	}
	else
		fputs(szText, stdout);

	// One entry for each line, without the line breaks
	if (QDebugIsLogging())
	{
		std::string lines = szText;
		size_t start = 0;
		while (start < lines.size())
		{
			size_t end = lines.find('\n', start);
			if (end == std::string::npos)
				end = lines.size();
			if (end > start)
				QDebugWriteEntry("%s", lines.substr(start, end - start).c_str());
			start = end + 1;
		}
	}
}
