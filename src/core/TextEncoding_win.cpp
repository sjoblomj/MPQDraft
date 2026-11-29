/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// TextEncoding_win.cpp : TextEncoding.h with Windows' conversions

#include "core/TextEncoding.h"
#include <windows.h>

static std::wstring toWide(UINT nCodePage, DWORD dwFlags, const std::string& text, bool& bValid)
{
	bValid = true;
	if (text.empty())
		return std::wstring();

	int size = MultiByteToWideChar(nCodePage, dwFlags, text.c_str(), (int)text.length(), NULL, 0);
	if (size == 0)
	{
		bValid = false;
		return std::wstring();
	}

	std::wstring wide(size, L'\0');
	MultiByteToWideChar(nCodePage, dwFlags, text.c_str(), (int)text.length(), &wide[0], size);
	return wide;
}

std::wstring utf8ToWide(const std::string& utf8)
{
	bool bValid;
	return toWide(CP_UTF8, 0, utf8, bValid);
}

bool wideToAnsi(const std::wstring& wide, std::string& ansi)
{
	ansi.clear();
	if (wide.empty())
		return true;

	// UTF-8 is a possible system code page, and doesn't accept these arguments.
	// It can also represent everything, so the check isn't needed.
	bool bCanFail = GetACP() != CP_UTF8;
	DWORD dwFlags = bCanFail ? WC_NO_BEST_FIT_CHARS : 0;
	BOOL bUsedDefaultChar = FALSE;
	LPBOOL lpbUsedDefaultChar = bCanFail ? &bUsedDefaultChar : NULL;

	int size = WideCharToMultiByte(CP_ACP, dwFlags, wide.c_str(), (int)wide.length(),
		NULL, 0, NULL, lpbUsedDefaultChar);
	if (size == 0)
		return false;

	ansi.resize(size);
	WideCharToMultiByte(CP_ACP, dwFlags, wide.c_str(), (int)wide.length(),
		&ansi[0], size, NULL, NULL);
	return !bUsedDefaultChar;
}

bool utf8ToAnsi(const std::string& utf8, std::string& ansi)
{
	bool bValid;
	const std::wstring wide = toWide(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, bValid);
	if (!bValid)
	{
		ansi.clear();
		return false;
	}
	return wideToAnsi(wide, ansi);
}

std::string ansiToUtf8(const std::string& ansi)
{
	bool bValid;
	const std::wstring wide = toWide(CP_ACP, 0, ansi, bValid);
	if (wide.empty())
		return std::string();

	int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.length(), NULL, 0, NULL, NULL);
	std::string utf8(size, '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.length(), &utf8[0], size, NULL, NULL);
	return utf8;
}

std::string utf8ToAnsiLossy(const std::string& utf8)
{
	const std::wstring wide = utf8ToWide(utf8);
	if (wide.empty())
		return std::string();

	const int size = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), (int)wide.length(), NULL, 0, NULL, NULL);
	if (size <= 0)
		return std::string();

	std::string ansi(size, '\0');
	WideCharToMultiByte(CP_ACP, 0, wide.c_str(), (int)wide.length(), &ansi[0], size, NULL, NULL);
	return ansi;
}

size_t lengthInCodePage(const std::string& utf8, unsigned int codePage)
{
	const std::wstring wide = utf8ToWide(utf8);
	if (wide.empty())
		return 0;
	const int size = WideCharToMultiByte(codePage ? codePage : CP_ACP, 0, wide.c_str(), (int)wide.length(), NULL, 0, NULL, NULL);
	return size > 0 ? (size_t)size : 0;
}

bool isLeadByteIn(unsigned int codePage, char c)
{
	return IsDBCSLeadByteEx(codePage ? codePage : CP_ACP, (BYTE)c) != FALSE;
}

unsigned int systemCodePage()
{
	return GetACP();
}
