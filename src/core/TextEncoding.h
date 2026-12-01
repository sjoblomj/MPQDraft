/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// TextEncoding.h : Conversions between UTF-8 and the system code page (ANSI).
//
// The patcher, Storm and the games all use ANSI APIs. Text from the command
// line and from new-style plugins is UTF-8.
//
// TextEncoding_win.cpp converts with Windows. TextEncoding_other.cpp is for
// building and testing elsewhere, where the system code page is taken to be
// UTF-8, so the conversions only check that the text is valid.

#ifndef TEXTENCODING_H
#define TEXTENCODING_H

#include <stddef.h>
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

// UTF-8's number as a code page, as Windows' CP_UTF8
static const unsigned int CODE_PAGE_UTF8 = 65001;

// The system code page's number, as Windows' GetACP gives it. Always UTF-8's
// on other systems.
unsigned int systemCodePage();

// How many bytes the text, in UTF-8, takes in the code page, or the system's
// for 0, where a Chinese, Japanese or Korean letter can take two
size_t lengthInCodePage(const std::string& utf8, unsigned int codePage);

// Whether the byte is the first of a two-byte character in the code page, or
// the system's for 0. Never in UTF-8, whose bytes after the first of a letter
// can't be mistaken for ASCII. Elsewhere than Windows, the Chinese, Japanese and
// Korean code pages are known too, so paths in them can be tested there. See
// CodePageText.h.
bool isLeadByteIn(unsigned int codePage, char c);

#endif // TEXTENCODING_H
