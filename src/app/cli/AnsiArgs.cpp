/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// AnsiArgs.cpp : Converts command-line values for the patcher

#include "AnsiArgs.h"
#include "../../core/LaunchPaths.h"
#include <windows.h>
#include <algorithm>

static std::wstring utf8ToWide(const std::string& utf8)
{
	if (utf8.empty())
		return std::wstring();

	int size = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.length(), NULL, 0);
	std::wstring wide(size, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.length(), &wide[0], size);
	return wide;
}

// Converts to the system code page. Best-fit conversion is turned off, as it
// could swap a character for a similar one and so name a different file.
static bool wideToAnsi(const std::wstring& wide, std::string& ansi)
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

static std::string unsupportedMessage(const std::string& value)
{
	return "\"" + value + "\" contains characters that can't be used with this system's "
		"language settings. Rename it, or change the system locale in Windows.";
}

static std::string convertWide(std::string& value, const std::wstring& wide)
{
	std::string ansi;
	if (!wideToAnsi(wide, ansi))
		return unsupportedMessage(value);

	value = ansi;
	return std::string();
}

// The length is checked after converting, as what matters is the bytes in the patcher's buffers
static std::string convertWidePath(std::string& value, const std::wstring& wide)
{
	std::string ansi;
	if (!wideToAnsi(wide, ansi))
		return unsupportedMessage(value);

	if (!isPathShortEnough(ansi))
		return "Path is too long: " + value;

	value = ansi;
	return std::string();
}

static bool makeFullPath(const std::wstring& path, std::wstring& fullPath)
{
	DWORD size = GetFullPathNameW(path.c_str(), 0, NULL, NULL);
	if (size == 0)
		return false;

	fullPath.resize(size);
	size = GetFullPathNameW(path.c_str(), size, &fullPath[0], NULL);
	if (size == 0 || size >= fullPath.size())
		return false;

	fullPath.resize(size);
	return true;
}

std::string ansiText(std::string& value)
{
	return convertWide(value, utf8ToWide(value));
}

std::string ansiRelativePath(std::string& value)
{
	std::wstring path = utf8ToWide(value);
	std::replace(path.begin(), path.end(), L'/', L'\\');
	return convertWidePath(value, path);
}

std::string ansiFullPath(std::string& value)
{
	// GetFullPathName also changes forward slashes to backslashes
	std::wstring fullPath;
	if (!makeFullPath(utf8ToWide(value), fullPath))
		return "Invalid path: " + value;

	return convertWidePath(value, fullPath);
}

std::string ansiExistingFile(std::string& value)
{
	std::wstring fullPath;
	if (!makeFullPath(utf8ToWide(value), fullPath))
		return "Invalid path: " + value;

	const std::string original = value;
	std::string error = convertWidePath(value, fullPath);
	if (!error.empty())
		return error;

	DWORD dwAttributes = GetFileAttributesW(fullPath.c_str());
	if (dwAttributes == INVALID_FILE_ATTRIBUTES)
		return "File does not exist: " + original;
	if (dwAttributes & FILE_ATTRIBUTE_DIRECTORY)
		return "File is actually a directory: " + original;

	return std::string();
}
