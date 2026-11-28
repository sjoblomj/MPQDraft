/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// CodePageText.h : Looking for characters in text in the system code page, or
// another, a character at a time. In a double-byte code page, such as 932 for
// Japanese or 950 for Chinese, the second byte of a letter can be '\\' or
// another ASCII character, so a byte that looks like one may be half a letter.
// A code page of 0 is the system's. Without Windows, each byte is a character.

#ifndef CODEPAGETEXT_H
#define CODEPAGETEXT_H

#include <string>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

// Whether the byte is the first of a two-byte character in that code page
inline bool isLeadByteIn(unsigned int codePage, char c)
{
#ifdef _WIN32
	return IsDBCSLeadByteEx(codePage ? codePage : CP_ACP, (BYTE)c) != FALSE;
#else
	(void)codePage;
	(void)c;
	return false;
#endif
}

// The length of the character that starts at position, which is 2 for a lead
// byte with a byte after it
inline size_t characterLengthAt(const std::string& text, size_t position, unsigned int codePage)
{
	return isLeadByteIn(codePage, text[position]) && position + 1 < text.size() ? 2 : 1;
}

// Where the last character that's one of these single bytes is, or npos
inline size_t findLastCharacterOf(const std::string& text, const char* lpszCharacters, unsigned int codePage)
{
	size_t found = std::string::npos;
	for (size_t i = 0; i < text.size(); i += characterLengthAt(text, i, codePage))
	{
		if (text[i] && strchr(lpszCharacters, text[i]))
			found = i;
	}
	return found;
}

// Whether the text ends in a character that's one of these single bytes
inline bool endsWithCharacterOf(const std::string& text, const char* lpszCharacters, unsigned int codePage)
{
	const size_t found = findLastCharacterOf(text, lpszCharacters, codePage);
	return found != std::string::npos && found + 1 == text.size();
}

#endif // CODEPAGETEXT_H
