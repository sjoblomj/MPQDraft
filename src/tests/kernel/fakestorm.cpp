/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// fakestorm.cpp : A stand-in for Storm.dll, so the tests can run the patching
// kernel without any of Blizzard's files.
//
// Like the real one, it exports its functions by ordinal only. CMake generates
// the export list, and can leave out the functions that aren't in every version
// of Storm. Its "MPQs" are text files with one "file name=contents" per line.

#include <windows.h>
#include <algorithm>
#include <fstream>
#include <map>
#include <string>
#include <vector>

struct FakeArchive
{
	DWORD dwPriority;
	std::map<std::string, std::string> files;
};

struct FakeFile
{
	std::string contents;
	size_t position;
};

static std::vector<FakeArchive*> g_archives;

static bool isArchive(HANDLE hMPQ)
{
	return std::find(g_archives.begin(), g_archives.end(), (FakeArchive*)hMPQ) != g_archives.end();
}

static BOOL openArchive(LPCSTR lpFileName, DWORD dwPriority, HANDLE* lphMPQ)
{
	// As bytes, as a SEMPQ is a program with the archive at its end
	std::ifstream file(lpFileName, std::ios::binary);
	if (!file.good())
	{
		SetLastError(ERROR_FILE_NOT_FOUND);
		return FALSE;
	}

	FakeArchive* pArchive = new FakeArchive();
	pArchive->dwPriority = dwPriority;

	std::string line;
	while (std::getline(file, line))
	{
		if (!line.empty() && line[line.size() - 1] == '\r')
			line.erase(line.size() - 1);
		const size_t separator = line.find('=');
		if (separator != std::string::npos)
			pArchive->files[line.substr(0, separator)] = line.substr(separator + 1);
	}

	g_archives.push_back(pArchive);
	*lphMPQ = (HANDLE)pArchive;
	return TRUE;
}

// With a handle, looks in that archive only. Without one, the highest priority wins.
static const std::string* findFile(HANDLE hMPQ, LPCSTR lpFileName)
{
	const std::string* pFound = NULL;
	DWORD dwFoundPriority = 0;

	for (const FakeArchive* pArchive : g_archives)
	{
		if (hMPQ && (HANDLE)pArchive != hMPQ)
			continue;

		auto it = pArchive->files.find(lpFileName);
		if (it != pArchive->files.end() && (!pFound || pArchive->dwPriority > dwFoundPriority))
		{
			pFound = &it->second;
			dwFoundPriority = pArchive->dwPriority;
		}
	}

	return pFound;
}

extern "C" {

// The Storm of StarCraft 1.05 to 1.07 refuses every flag, as if the archive had to be on a disc that isn't there
static bool refusesFlags()
{
	const char* lpszRefuses = getenv("MPQDRAFT_TEST_STORM_REFUSES_FLAGS");
	return lpszRefuses && *lpszRefuses;
}

BOOL WINAPI SFileOpenArchive(LPCSTR lpFileName, DWORD dwPriority, DWORD dwFlags, HANDLE* lphMPQ)
{
	if (dwFlags && refusesFlags())
	{
		SetLastError(ERROR_INVALID_DRIVE);
		return FALSE;
	}
	return openArchive(lpFileName, dwPriority, lphMPQ);
}

BOOL WINAPI SFileCloseArchive(HANDLE hMPQ)
{
	if (!isArchive(hMPQ))
		return FALSE;

	g_archives.erase(std::find(g_archives.begin(), g_archives.end(), (FakeArchive*)hMPQ));
	delete (FakeArchive*)hMPQ;
	return TRUE;
}

// The Storms of Diablo 1.00 and Hellfire need an archive here, and only search them all in SFileOpenFile
static bool needsArchive()
{
	const char* lpszNeeds = getenv("MPQDRAFT_TEST_STORM_NEEDS_ARCHIVE");
	return lpszNeeds && *lpszNeeds;
}

static BOOL openFile(HANDLE hMPQ, LPCSTR lpFileName, HANDLE* lphFile)
{
	const std::string* pContents = findFile(hMPQ, lpFileName);
	if (!pContents)
	{
		SetLastError(ERROR_FILE_NOT_FOUND);
		return FALSE;
	}

	*lphFile = (HANDLE)new FakeFile{*pContents, 0};
	return TRUE;
}

BOOL WINAPI SFileOpenFileEx(HANDLE hMPQ, LPCSTR lpFileName, DWORD, HANDLE* lphFile)
{
	if (!hMPQ && needsArchive())
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	return openFile(hMPQ, lpFileName, lphFile);
}

BOOL WINAPI SFileOpenFile(LPCSTR lpFileName, HANDLE* lphFile)
{
	return openFile(NULL, lpFileName, lphFile);
}

DWORD WINAPI SFileGetFileSize(HANDLE hFile, LPDWORD lpFileSizeHigh)
{
	if (lpFileSizeHigh)
		*lpFileSizeHigh = 0;
	return (DWORD)((FakeFile*)hFile)->contents.size();
}

BOOL WINAPI SFileReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nBytes, LPDWORD lpnBytesRead, LPVOID)
{
	FakeFile* pFile = (FakeFile*)hFile;
	const size_t nRemaining = pFile->contents.size() - pFile->position;
	const DWORD nToRead = (DWORD)std::min((size_t)nBytes, nRemaining);

	memcpy(lpBuffer, pFile->contents.data() + pFile->position, nToRead);
	pFile->position += nToRead;
	*lpnBytesRead = nToRead;
	return TRUE;
}

BOOL WINAPI SFileCloseFile(HANDLE hFile)
{
	delete (FakeFile*)hFile;
	return TRUE;
}

// The functions below aren't in every version of Storm. The real ones are more
// capable, but these do what's needed to see that a call arrives.

static BOOL loadFile(HANDLE hMPQ, LPCSTR lpFileName, LPVOID* lplpFileData, LPDWORD lpFileSize)
{
	const std::string* pContents = findFile(hMPQ, lpFileName);
	if (!pContents)
		return FALSE;

	char* lpData = new char[pContents->size() + 1];
	memcpy(lpData, pContents->c_str(), pContents->size() + 1);
	*lplpFileData = lpData;
	if (lpFileSize)
		*lpFileSize = (DWORD)pContents->size();
	return TRUE;
}

BOOL WINAPI SFileLoadFileEx(HANDLE hMPQ, LPCSTR lpFileName, LPVOID* lplpFileData, LPDWORD lpFileSize, DWORD, DWORD, DWORD)
{
	return loadFile(hMPQ, lpFileName, lplpFileData, lpFileSize);
}

BOOL WINAPI SFileLoadFileEx2(HANDLE hMPQ, LPCSTR lpFileName, LPVOID* lplpFileData, LPDWORD lpFileSize, DWORD, DWORD, DWORD, DWORD)
{
	return loadFile(hMPQ, lpFileName, lplpFileData, lpFileSize);
}

// An archive inside an archive is a file there that holds the path of the "MPQ"
// to open. With a parent, only that archive is looked in. Without one, the
// highest priority wins, and a name no open archive has is taken as a path.
static BOOL openChildArchive(HANDLE hParent, LPCSTR lpszName, DWORD dwPriority, HANDLE* lphMPQ)
{
	const std::string* pPath = findFile(hParent, lpszName);
	if (pPath)
	{
		// A copy, as opening the archive adds to the list the path is kept in
		const std::string path = *pPath;
		return openArchive(path.c_str(), dwPriority, lphMPQ);
	}

	if (hParent)
	{
		SetLastError(ERROR_FILE_NOT_FOUND);
		return FALSE;
	}
	return openArchive(lpszName, dwPriority, lphMPQ);
}

BOOL WINAPI SFileOpenFileAsArchive(HANDLE hParent, LPCSTR lpszFileName, DWORD dwPriority, DWORD, HANDLE* lphMPQ)
{
	return openChildArchive(hParent, lpszFileName, dwPriority, lphMPQ);
}

BOOL WINAPI SFileOpenPathAsArchive(HANDLE hParent, LPCSTR lpszPath, DWORD dwPriority, DWORD, HANDLE* lphMPQ)
{
	return openChildArchive(hParent, lpszPath, dwPriority, lphMPQ);
}

}
