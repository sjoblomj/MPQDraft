/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// System_win.cpp : System.h with Windows

#include "core/System.h"
#include "core/PEResources.h"
#include "common/QResource.h"
#include "core/TextEncoding.h"
#include "common/FunctionCast.h"
#include "common/QDebug.h"
#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <stdio.h>
#include <string.h>

// --- Files ----------------------------------------------------------------

bool fileExists(const std::string &path)
{
	const DWORD dwAttributes = GetFileAttributesA(path.c_str());
	return dwAttributes != INVALID_FILE_ATTRIBUTES && !(dwAttributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool fileExistsUtf8(const std::string &path)
{
	const DWORD dwAttributes = GetFileAttributesW(utf8ToWide(path).c_str());
	return dwAttributes != INVALID_FILE_ATTRIBUTES && !(dwAttributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool deleteFile(const std::string &path)
{
	return DeleteFileA(path.c_str()) != FALSE;
}

bool isRelativePath(const std::string &path)
{
	return PathIsRelativeA(path.c_str()) != FALSE;
}

bool isRelativePathUtf8(const std::string &path)
{
	return PathIsRelativeW(utf8ToWide(path).c_str()) != FALSE;
}

bool canonicalPath(const std::string &path, std::string &canonical)
{
	char szCanonical[MAX_PATH];
	if (path.size() >= MAX_PATH || !PathCanonicalizeA(szCanonical, path.c_str()))
		return false;
	canonical = szCanonical;
	return true;
}

// UTF-16 to UTF-8, which every letter has
static std::string wideToUtf8(const std::wstring &wide)
{
	if (wide.empty())
		return std::string();
	const int nBytes = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), NULL, 0, NULL, NULL);
	std::string utf8(nBytes, '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), &utf8[0], nBytes, NULL, NULL);
	return utf8;
}

bool folderExistsUtf8(const std::string &path)
{
	const DWORD dwAttributes = GetFileAttributesW(utf8ToWide(path).c_str());
	return dwAttributes != INVALID_FILE_ATTRIBUTES && (dwAttributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool makeFullPathUtf8(const std::string &path, std::string &fullPath)
{
	const std::wstring wide = utf8ToWide(path);
	const DWORD nLength = GetFullPathNameW(wide.c_str(), 0, NULL, NULL);
	if (nLength == 0)
		return false;
	std::wstring full(nLength, L'\0');
	const DWORD nWritten = GetFullPathNameW(wide.c_str(), nLength, &full[0], NULL);
	if (nWritten == 0 || nWritten >= nLength)
		return false;
	full.resize(nWritten);
	fullPath = wideToUtf8(full);
	return true;
}

std::string fullPathUtf8(const std::string &path)
{
	std::string fullPath;
	return makeFullPathUtf8(path, fullPath) ? fullPath : path;
}

std::string createTemporaryFile(const char *lpszPrefix)
{
	// In the run's own folder, which is deleted as the run ends, or by the next run if this one was ended
	char szFolder[MAX_PATH + 1] = "", szPath[MAX_PATH] = "";
	if (!GetTemporaryFolder(szFolder) || !GetTempFileNameA(szFolder, lpszPrefix, 0, szPath))
		return std::string();
	return szPath;
}

// --- The registry -----------------------------------------------------------

std::vector<std::string> registryStrings(const std::string &key, const std::string &valueName)
{
	const std::wstring wideKey = utf8ToWide(key);
	const std::wstring wideValue = utf8ToWide(valueName);

	std::vector<std::string> values;
	for (HKEY hRoot : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
	{
		HKEY hKey;
		if (RegOpenKeyExW(hRoot, wideKey.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS)
			continue;

		wchar_t szValue[MAX_PATH + 1];
		DWORD dwValueType = 0;
		DWORD dwValueSize = sizeof(szValue) - sizeof(wchar_t);
		const LONG nResult = RegQueryValueExW(hKey, wideValue.c_str(), NULL, &dwValueType, (LPBYTE)szValue, &dwValueSize);
		RegCloseKey(hKey);

		if (nResult != ERROR_SUCCESS || (dwValueType != REG_SZ && dwValueType != REG_EXPAND_SZ))
			continue;

		// One that doesn't end in a null is read as if it did
		szValue[dwValueSize / sizeof(wchar_t)] = L'\0';
		values.push_back(wideToUtf8(szValue));
	}
	return values;
}

// --- Programs and DLLs ----------------------------------------------------

std::string getProgramVersion(const std::string &path)
{
	if (path.empty())
		return std::string();
	DWORD dwHandle = 0;
	const DWORD nSize = GetFileVersionInfoSizeA(path.c_str(), &dwHandle);
	if (nSize == 0)
		return std::string();
	std::vector<char> data(nSize);
	VS_FIXEDFILEINFO *lpInfo = NULL;
	UINT nInfoSize = 0;
	if (!GetFileVersionInfoA(path.c_str(), 0, nSize, data.data())
		|| !VerQueryValueA(data.data(), "\\", (LPVOID *)&lpInfo, &nInfoSize)
		|| !lpInfo || nInfoSize < sizeof(VS_FIXEDFILEINFO))
		return std::string();
	return std::to_string(HIWORD(lpInfo->dwFileVersionMS)) + "." + std::to_string(LOWORD(lpInfo->dwFileVersionMS)) + "."
		+ std::to_string(HIWORD(lpInfo->dwFileVersionLS)) + "." + std::to_string(LOWORD(lpInfo->dwFileVersionLS));
}

bool programHasIconUtf8(const std::string &path)
{
	// -1 asks how many there are, which is UINT_MAX for a file that can't be read
	const UINT nIcons = path.empty() ? 0 : ExtractIconExW(utf8ToWide(path).c_str(), -1, NULL, NULL, 0);
	return nIcons > 0 && nIcons != UINT_MAX;
}

LibraryHandle loadLibrary(const std::string &path, bool besideItFirst, unsigned long &error)
{
	HMODULE hModule = LoadLibraryExA(path.c_str(), NULL, besideItFirst ? LOAD_WITH_ALTERED_SEARCH_PATH : 0);
	error = hModule ? ERROR_SUCCESS : GetLastError();
	return hModule;
}

LibraryFunction findLibraryFunction(LibraryHandle library, const char *lpszName)
{
	return FunctionCast<LibraryFunction>(GetProcAddress((HMODULE)library, lpszName));
}

void freeLibrary(LibraryHandle library)
{
	if (library)
		FreeLibrary((HMODULE)library);
}

bool readLibraryResource(const std::string &path, const char *lpszName, unsigned int type,
	size_t maxSize, bool &found, std::string &data, unsigned long &error)
{
	found = false;
	data.clear();
	error = ERROR_SUCCESS;

	// As data, so none of its code runs, not even DllMain
	HMODULE hModule = LoadLibraryExA(path.c_str(), NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
	if (!hModule)
	{
		error = GetLastError();
		return false;
	}

	// Windows also loads a file that was cut off, as data, and would read past its end
	if (!isWholeProgram(path))
	{
		FreeLibrary(hModule);
		error = ERROR_BAD_EXE_FORMAT;
		return false;
	}

	bool bResult = true;
	HRSRC hResource = FindResourceA(hModule, lpszName, MAKEINTRESOURCEA(type));
	if (hResource)
	{
		const DWORD nSize = SizeofResource(hModule, hResource);
		HGLOBAL hData = LoadResource(hModule, hResource);
		const void *lpData = hData ? LockResource(hData) : NULL;
		if (!lpData)
		{
			error = GetLastError();
			bResult = false;
		}
		else if (nSize > maxSize)
			bResult = false;
		else
		{
			data.assign((const char *)lpData, nSize);
			found = true;
		}
	}

	FreeLibrary(hModule);
	return bResult;
}

// --- Errors ---------------------------------------------------------------

std::string systemErrorText(unsigned long error, const std::string &path)
{
	char szMessage[512] = "";
	FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, error, 0, szMessage, sizeof(szMessage), NULL);

	// Such as "%1 is not a valid Win32 application." Without a path, the place is left as it is.
	std::string text = szMessage;
	for (size_t place = path.empty() ? std::string::npos : text.find("%1"); place != std::string::npos; place = text.find("%1", place + path.size()))
		text.replace(place, 2, path);
	return text;
}

// --- The user ---------------------------------------------------------------

// Whether the text can be part of a language tag: English letters, digits and '-'
static bool isTagPart(const char *lpszText)
{
	if (!*lpszText)
		return false;
	for (; *lpszText; lpszText++)
	{
		const char c = *lpszText;
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'))
			return false;
	}
	return true;
}

std::string systemLanguageTag()
{
	char szLanguage[16] = "", szCountry[16] = "";
	const LCID lcid = MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT);
	if (!GetLocaleInfoA(lcid, LOCALE_SISO639LANGNAME, szLanguage, sizeof(szLanguage)) || !isTagPart(szLanguage) || szLanguage[0] == '-')
		strcpy(szLanguage, "en");

	if (GetLocaleInfoA(lcid, LOCALE_SISO3166CTRYNAME, szCountry, sizeof(szCountry)) && isTagPart(szCountry))
		return std::string(szLanguage) + "-" + szCountry;
	return szLanguage;
}

// --- The debug log ----------------------------------------------------------

std::string debugLogFolder()
{
	return QDebugLogFolder();
}

bool openDebugLog(const char *lpszProgramName)
{
	return QDebugOpenLogFile(lpszProgramName, NULL, 0) != FALSE;
}

void writeDebugLog(const std::string &line)
{
	QDebugWriteEntry("%s", line.c_str());
}

void closeDebugLog()
{
	QDebugCloseLogFile();
}
