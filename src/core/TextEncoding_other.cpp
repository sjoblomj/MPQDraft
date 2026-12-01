/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// TextEncoding_other.cpp : TextEncoding.h for systems other than Windows,
// whose file names are taken to be UTF-8. "The system code page" is UTF-8
// here, so text goes through as it is, once it's known to be valid.

#include "core/TextEncoding.h"

static const char32_t REPLACEMENT_CHARACTER = 0xFFFD;

// The letter that starts at position, which is moved past it. Returns false,
// moving past one byte, for a byte that doesn't start a valid letter: an
// overlong form, a surrogate, or one beyond U+10FFFF.
static bool decodeUtf8(const std::string& text, size_t& position, char32_t& letter)
{
	const unsigned char first = (unsigned char)text[position];
	size_t length = first < 0x80 ? 1 : (first & 0xE0) == 0xC0 ? 2 : (first & 0xF0) == 0xE0 ? 3 : (first & 0xF8) == 0xF0 ? 4 : 0;
	if (length == 0 || position + length > text.size())
	{
		position++;
		return false;
	}

	char32_t value = length == 1 ? first : length == 2 ? (first & 0x1F) : length == 3 ? (first & 0x0F) : (first & 0x07);
	for (size_t i = 1; i < length; i++)
	{
		const unsigned char next = (unsigned char)text[position + i];
		if ((next & 0xC0) != 0x80)
		{
			position++;
			return false;
		}
		value = (value << 6) | (next & 0x3F);
	}

	static const char32_t smallest[] = { 0, 0, 0x80, 0x800, 0x10000 };
	if (value < smallest[length] || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF))
	{
		position++;
		return false;
	}
	position += length;
	letter = value;
	return true;
}

static void encodeUtf8(char32_t letter, std::string& text)
{
	if (letter < 0x80)
		text += (char)letter;
	else if (letter < 0x800)
	{
		text += (char)(0xC0 | (letter >> 6));
		text += (char)(0x80 | (letter & 0x3F));
	}
	else if (letter < 0x10000)
	{
		text += (char)(0xE0 | (letter >> 12));
		text += (char)(0x80 | ((letter >> 6) & 0x3F));
		text += (char)(0x80 | (letter & 0x3F));
	}
	else
	{
		text += (char)(0xF0 | (letter >> 18));
		text += (char)(0x80 | ((letter >> 12) & 0x3F));
		text += (char)(0x80 | ((letter >> 6) & 0x3F));
		text += (char)(0x80 | (letter & 0x3F));
	}
}

static bool isValidUtf8(const std::string& text)
{
	size_t position = 0;
	char32_t letter;
	while (position < text.size())
	{
		if (!decodeUtf8(text, position, letter))
			return false;
	}
	return true;
}

// The text with what isn't valid UTF-8 replaced, a byte at a time
static std::string validUtf8(const std::string& text)
{
	std::string valid;
	size_t position = 0;
	char32_t letter;
	while (position < text.size())
		encodeUtf8(decodeUtf8(text, position, letter) ? letter : REPLACEMENT_CHARACTER, valid);
	return valid;
}

std::wstring utf8ToWide(const std::string& utf8)
{
	std::wstring wide;
	size_t position = 0;
	char32_t letter;
	while (position < utf8.size())
	{
		if (!decodeUtf8(utf8, position, letter))
			letter = REPLACEMENT_CHARACTER;
		if (sizeof(wchar_t) == 2 && letter >= 0x10000)
		{
			wide += (wchar_t)(0xD800 + ((letter - 0x10000) >> 10));
			wide += (wchar_t)(0xDC00 + ((letter - 0x10000) & 0x3FF));
		}
		else
			wide += (wchar_t)letter;
	}
	return wide;
}

bool wideToAnsi(const std::wstring& wide, std::string& ansi)
{
	ansi.clear();
	for (size_t i = 0; i < wide.size(); i++)
	{
		char32_t letter = (char32_t)wide[i];
		if (sizeof(wchar_t) == 2 && letter >= 0xD800 && letter <= 0xDBFF && i + 1 < wide.size()
			&& (char32_t)wide[i + 1] >= 0xDC00 && (char32_t)wide[i + 1] <= 0xDFFF)
		{
			letter = 0x10000 + ((letter - 0xD800) << 10) + ((char32_t)wide[i + 1] - 0xDC00);
			i++;
		}
		if (letter > 0x10FFFF || (letter >= 0xD800 && letter <= 0xDFFF))
		{
			ansi.clear();
			return false;
		}
		encodeUtf8(letter, ansi);
	}
	return true;
}

bool utf8ToAnsi(const std::string& utf8, std::string& ansi)
{
	if (!isValidUtf8(utf8))
	{
		ansi.clear();
		return false;
	}
	ansi = utf8;
	return true;
}

std::string ansiToUtf8(const std::string& ansi)
{
	return validUtf8(ansi);
}

std::string utf8ToAnsiLossy(const std::string& utf8)
{
	return validUtf8(utf8);
}

size_t lengthInCodePage(const std::string& utf8, unsigned int codePage)
{
	(void)codePage;  // Without Windows' tables, every code page is measured as UTF-8
	return validUtf8(utf8).size();
}

// The double-byte code pages' lead bytes, as Windows has them, so that paths in
// them are taken apart the same way here. The system's own, for 0, is UTF-8.
bool isLeadByteIn(unsigned int codePage, char c)
{
	const unsigned char byte = (unsigned char)c;
	switch (codePage)
	{
	case 932:  // Japanese
		return (byte >= 0x81 && byte <= 0x9F) || (byte >= 0xE0 && byte <= 0xFC);
	case 936:  // Simplified Chinese
	case 949:  // Korean
	case 950:  // Traditional Chinese
		return byte >= 0x81 && byte <= 0xFE;
	default:
		return false;
	}
}

unsigned int systemCodePage()
{
	return CODE_PAGE_UTF8;
}
