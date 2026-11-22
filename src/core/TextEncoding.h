/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// TextEncoding.h : Conversions between UTF-8 and the system code page (ANSI).
//
// The patcher, Storm and the games all use ANSI APIs. Text from the command
// line and from new-style plugins is UTF-8.

#ifndef TEXTENCODING_H
#define TEXTENCODING_H

#ifdef _WIN32

#include <string>

// Invalid UTF-8 becomes replacement characters
std::wstring utf8ToWide(const std::string& utf8);

// Converts to the system code page. Returns false if it can't represent the
// text exactly. Best-fit conversion is turned off, as it could swap a
// character for a similar one and so name a different file.
bool wideToAnsi(const std::wstring& wide, std::string& ansi);

// Same as wideToAnsi, from UTF-8. Also returns false for invalid UTF-8.
bool utf8ToAnsi(const std::string& utf8, std::string& ansi);

std::string ansiToUtf8(const std::string& ansi);

// Converts to the system code page for showing, such as in a terminal: what
// it can't represent becomes '?' or a similar character, and invalid UTF-8
// becomes replacement characters, so there's always something to read. Not
// for file names, which have to be exact.
std::string utf8ToAnsiLossy(const std::string& utf8);

#endif // _WIN32

#endif // TEXTENCODING_H
