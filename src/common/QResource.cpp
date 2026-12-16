/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

#include "common/QResource.h"
#include <algorithm>
#include <string>
#include <vector>
#include <assert.h>

BOOL AddTempFileToList(LPCSTR lpszFileName);

// An EFS file starts at a multiple of this in the file it's in
#define SECTOR_SIZE 512
// What the end of an EFS file is padded to
#define FILE_GRANULARITY 4096

// Everything in an EFS file is little endian

#define EFS_SIGNATURE 0x20534645

#include <pshpack1.h>
struct EFSFILEHEADER
{
	DWORD dwSignature;
	union
	{
		// So far there's only one version
		DWORD dwVersion;
		BYTE byVersion[4]; // Should be 1, 0, 0, 0
	};
	DWORD dwFileSize;
	// Counted from the header, as all offsets in an EFS file are
	DWORD dwDirectoryOffset;
	DWORD dwNumDirectoryEntries;
	// Unused
	DWORD dwUnused14;
	DWORD dwUnused18;
	DWORD dwUnused1C;
};

struct EFSDIRECTORYENTRY
{
	DWORD dwComponentID;
	DWORD dwFileID;
	DWORD dwData;
	// Counted from the header
	DWORD dwOffset;
	DWORD dwSize;
	// Unused
	DWORD dwFlags;
};
#include <poppack.h>

// An EFS file being written
struct EFSFILEHANDLEFORWRITE
{
	HANDLE hFile;
	BOOL bModified;
	// Where the header is in the file on disk
	DWORD dwHeaderOffset;
	// The list of files, kept in memory until the end
	EFSDIRECTORYENTRY *pDirectory;
	DWORD nNumDirectoryEntries;
	// How many pDirectory has room for
	DWORD nMaxDirectoryEntries;
	// Where the next file goes, counted from the header
	DWORD dwInsertPoint;
};

// The temporary files extracted, for DeleteTemporaryFiles to delete
struct EXTRACTEDFILE
{
	EXTRACTEDFILE *pNext;
	char szFileName[MAX_PATH + 1];
};

// Protected by csExtrListLock
EXTRACTEDFILE *pFirstExtractedFile = NULL, *pLastExtractedFile = NULL;

CRITICAL_SECTION csExtrListLock;

// The folder this run unpacks into, empty until it's made, and the lock beside it that's held open meanwhile. Protected by csExtrListLock.
static char szRunFolder[MAX_PATH + 1] = "";
static HANDLE hRunLock = INVALID_HANDLE_VALUE;

static void DeleteFolderTree(IN const std::string &folder);

BOOL AddTempFileToList(IN LPCSTR lpszFileName)
{
	assert(lpszFileName);

	EXTRACTEDFILE *pExtrFile = (EXTRACTEDFILE *)malloc(sizeof(EXTRACTEDFILE));
	if (!pExtrFile)
		return FALSE;

	pExtrFile->pNext = NULL;

	strncpy(pExtrFile->szFileName, lpszFileName, sizeof(pExtrFile->szFileName));
	pExtrFile->szFileName[sizeof(pExtrFile->szFileName) - 1] = '\0';

	EnterCriticalSection(&csExtrListLock);
	if (pFirstExtractedFile)
	{
		pLastExtractedFile->pNext = pExtrFile;
		pLastExtractedFile = pExtrFile;
	}
	else
		pFirstExtractedFile = pLastExtractedFile = pExtrFile;
	LeaveCriticalSection(&csExtrListLock);

	return TRUE;
}

void WINAPI QResourceInitialize()
{
	InitializeCriticalSection(&csExtrListLock);
}

void WINAPI QResourceDestroy()
{
	// The files themselves aren't deleted
	EXTRACTEDFILE *pExtrFile = pFirstExtractedFile;
	while (pExtrFile)
	{
		EXTRACTEDFILE *pNextExtrFile = pExtrFile->pNext;

		free(pExtrFile);

		pExtrFile = pNextExtrFile;
	}

	pFirstExtractedFile = pLastExtractedFile = NULL;

	DeleteCriticalSection(&csExtrListLock);
}

BOOL WINAPI DeleteTemporaryFiles()
{
	EnterCriticalSection(&csExtrListLock);
	EXTRACTEDFILE *pExtrFile = pFirstExtractedFile;
	while (pExtrFile)
	{
		EXTRACTEDFILE *pNextExtrFile = pExtrFile->pNext;

		DeleteFileA(pExtrFile->szFileName);
		free(pExtrFile);

		pExtrFile = pNextExtrFile;
	}
	pFirstExtractedFile = pLastExtractedFile = NULL;

	// Everything in the run's folder is the run's own. What's still in use stays, and once the lock is closed, a later run deletes it.
	if (szRunFolder[0])
	{
		DeleteFolderTree(szRunFolder);
		CloseHandle(hRunLock);
		hRunLock = INVALID_HANDLE_VALUE;

		// And the MPQDraft folder, if this was the last run, and left nothing
		const char *lpszLastSlash = strrchr(szRunFolder, '\\');
		if (lpszLastSlash)
			RemoveDirectoryA(std::string(szRunFolder, lpszLastSlash - szRunFolder).c_str());
		szRunFolder[0] = '\0';
	}
	LeaveCriticalSection(&csExtrListLock);

	return TRUE;
}

// The MPQDraft folder in the Windows temporary folder, without a final backslash
static BOOL GetMPQDraftTempFolder(OUT std::string &folder)
{
	char szTempDir[MAX_PATH + 1];
	const DWORD nLength = GetTempPathA(sizeof(szTempDir), szTempDir);
	if (!nLength || nLength >= sizeof(szTempDir))
		return FALSE;

	folder.assign(szTempDir, nLength);
	if (folder[folder.size() - 1] != '\\')
		folder += '\\';
	folder += "MPQDraft";
	return TRUE;
}

// Deletes a folder and what's in it, as far as it can. A junction is removed, not followed.
static void DeleteFolderTree(IN const std::string &folder)
{
	WIN32_FIND_DATAA findData;
	HANDLE hFind = FindFirstFileA((folder + "\\*").c_str(), &findData);
	if (hFind != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (!strcmp(findData.cFileName, ".") || !strcmp(findData.cFileName, ".."))
				continue;

			const std::string path = folder + "\\" + findData.cFileName;
			if ((findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
				DeleteFolderTree(path);
			else if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				RemoveDirectoryA(path.c_str());
			else
				DeleteFileA(path.c_str());
		} while (FindNextFileA(hFind, &findData));
		FindClose(hFind);
	}
	RemoveDirectoryA(folder.c_str());
}

BOOL WINAPI GetTemporaryFolder(OUT LPSTR lpszFolder)
{
	assert(lpszFolder);

	EnterCriticalSection(&csExtrListLock);

	std::string base;
	if (!szRunFolder[0] && GetMPQDraftTempFolder(base))
	{
		// The lock is a file GetTempFileName makes with a name of its own, and the folder has that name without ".tmp". The lock is held before the folder is made, so another run never finds the folder without it. Another run may delete the lock before it's opened, or a folder of that name may be left from a run that ended; then another name is tried.
		// The MPQDraft folder itself is removed when the last run ends, which may be just now.
		for (int nTries = 0; nTries < 16 && !szRunFolder[0]; nTries++)
		{
			char szLock[MAX_PATH + 1];
			if (!CreateDirectoryA(base.c_str(), NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
				break;
			if (!GetTempFileNameA(base.c_str(), "Run", 0, szLock))
				continue;

			// Not shared for deleting, so that another run can't delete it while it's held, and deleted when it's closed, which Windows does when the process ends, however it ends
			HANDLE hLock = CreateFileA(szLock, GENERIC_READ | GENERIC_WRITE | DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
				OPEN_EXISTING, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
			if (hLock == INVALID_HANDLE_VALUE)
			{
				DeleteFileA(szLock);
				continue;
			}

			const std::string folder(szLock, strlen(szLock) - 4);
			if (CreateDirectoryA(folder.c_str(), NULL))
			{
				strcpy(szRunFolder, folder.c_str());
				hRunLock = hLock;
			}
			else
				CloseHandle(hLock);
		}
	}

	const BOOL bRetVal = szRunFolder[0] != '\0';
	if (bRetVal)
		strcpy(lpszFolder, szRunFolder);

	LeaveCriticalSection(&csExtrListLock);

	return bRetVal;
}

void WINAPI DeleteLeftoverTemporaryFiles()
{
	std::string base;
	if (!GetMPQDraftTempFolder(base))
		return;

	EnterCriticalSection(&csExtrListLock);
	const std::string ownFolder = szRunFolder;
	LeaveCriticalSection(&csExtrListLock);

	std::vector<WIN32_FIND_DATAA> entries;
	WIN32_FIND_DATAA findData;
	HANDLE hFind = FindFirstFileA((base + "\\*").c_str(), &findData);
	if (hFind == INVALID_HANDLE_VALUE)
		return;
	do
	{
		if (strcmp(findData.cFileName, ".") && strcmp(findData.cFileName, ".."))
			entries.push_back(findData);
	} while (FindNextFileA(hFind, &findData));
	FindClose(hFind);

	for (size_t i = 0; i < entries.size(); i++)
	{
		const std::string path = base + "\\" + entries[i].cFileName;
		if (!(entries[i].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
		{
			// A lock that a run still holds can't be deleted
			DeleteFileA(path.c_str());
			continue;
		}
		if (!lstrcmpiA(path.c_str(), ownFolder.c_str()))
			continue;
		if (entries[i].dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
		{
			RemoveDirectoryA(path.c_str());
			continue;
		}

		// A run still going holds its lock, so it can't be deleted
		if (!DeleteFileA((path + ".tmp").c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND)
			continue;
		DeleteFolderTree(path);
	}

	// Only if it's empty, so no run is going
	RemoveDirectoryA(base.c_str());
}

BOOL WINAPI LookupResource(IN HMODULE hModule, IN LPCSTR lpszResName, IN LPCSTR lpszResType, OUT LPCVOID *lpvResData, OUT LPDWORD lpdwResSize)
{
	assert(lpszResName);
	assert(lpszResType);
	assert(lpvResData);
	assert(lpdwResSize);

	// hModule may be NULL here, for the process's EXE
	HRSRC hResInfo = FindResourceA(hModule, lpszResName, lpszResType);
	if (!hResInfo)
		return FALSE;

	HGLOBAL hResData = LoadResource(hModule, hResInfo);
	if (!hResData)
		return FALSE;

	*lpvResData = LockResource(hResData);
	if (!(*lpvResData))
		return FALSE;

	*lpdwResSize = SizeofResource(hModule, hResInfo);

	return TRUE;
}

BOOL WINAPI ExtractResource(IN HMODULE hModule, IN LPCSTR lpszResName, IN LPCSTR lpszResType, IN LPCSTR lpszFileName)
{
	assert(lpszResName);
	assert(lpszResType);
	assert(lpszFileName);

	LPCVOID lpvResData;
	DWORD dwResSize, dwBytesWritten;
	if (!LookupResource(hModule, lpszResName, lpszResType, &lpvResData, &dwResSize))
		return FALSE;

	BOOL bRetVal = FALSE;
	HANDLE hOutFile = CreateFileA(lpszFileName, GENERIC_READ 
		| GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	if (hOutFile != INVALID_HANDLE_VALUE)
	{
		// In one go, as all of it is mapped into memory
		if (WriteFile(hOutFile, lpvResData, dwResSize, &dwBytesWritten, NULL)
			&& (dwBytesWritten == dwResSize))
		{
			SetEndOfFile(hOutFile);

			bRetVal = TRUE;
		}

		CloseHandle(hOutFile);

		if (!bRetVal)
			DeleteFileA(lpszFileName);
	}

	return bRetVal;
}

BOOL WINAPI ExtractTempResource(IN HMODULE hModule, IN LPCSTR lpszResName, IN LPCSTR lpszResType, OUT LPSTR lpszOutFileName)
{
	assert(lpszResName);
	assert(lpszResType);
	assert(lpszOutFileName);

	// With a name that isn't taken
	char szTempDir[MAX_PATH + 1], szTempFileName[MAX_PATH + 1];
	if (!GetTemporaryFolder(szTempDir) ||
		!GetTempFileNameA(szTempDir, "Resource", 0, szTempFileName))
		return FALSE;
	
	if (!ExtractResource(hModule, lpszResName, lpszResType, szTempFileName))
		return FALSE;

	if (!AddTempFileToList(szTempFileName))
	{
		DeleteFileA(szTempFileName);

		return FALSE;
	}

	strcpy(lpszOutFileName, szTempFileName);

	return TRUE;
}

// Whether an EFS archive, with its directory and every file in it, lies within the bytes there are from its header on. The numbers are the file's own, and a SEMPQ may be cut short or damaged, so they're added up in 64 bits: a sum too large for 32 bits would otherwise pass as a small one.
static BOOL IsEFSArchiveWithinFile(
	IN DWORD dwArchiveSize,
	IN DWORD dwDirectoryOffset,
	IN DWORD nNumDirEntries,
	// If it's been read, to check each file in it as well
	IN OPTIONAL const EFSDIRECTORYENTRY *pDirectory,
	IN ULONGLONG nBytesFromHeader
)
{
	if (dwArchiveSize > nBytesFromHeader)
		return FALSE;

	if ((ULONGLONG)dwDirectoryOffset + (ULONGLONG)nNumDirEntries * sizeof(EFSDIRECTORYENTRY) > nBytesFromHeader)
		return FALSE;

	for (DWORD iCurDirEntry = 0; pDirectory && iCurDirEntry < nNumDirEntries; iCurDirEntry++)
	{
		if (pDirectory[iCurDirEntry].dwSize == 0)
			continue;

		if ((ULONGLONG)pDirectory[iCurDirEntry].dwOffset + pDirectory[iCurDirEntry].dwSize > nBytesFromHeader)
			return FALSE;
	}

	return TRUE;
}

// Finds an EFS file's header in a file on disk
BOOL FindEFSHeader(
	IN HANDLE hEFSFile,
	OUT LPDWORD lpdwHeaderOffset
)
{
	assert(hEFSFile != INVALID_HANDLE_VALUE);
	assert(lpdwHeaderOffset);

	EFSFILEHEADER header;
	DWORD dwFileOffset = 0, dwFileSize = GetFileSize(hEFSFile, NULL),
		dwBytesRead;

	while ((dwFileOffset + sizeof(EFSFILEHEADER)) <= dwFileSize)
	{
		SetFilePointer(hEFSFile, dwFileOffset, NULL, FILE_BEGIN);
		if (!ReadFile(hEFSFile, &header, sizeof(EFSFILEHEADER), &dwBytesRead, NULL) ||
			(dwBytesRead < sizeof(EFSFILEHEADER)))
			return FALSE;

		// The signature may turn up by chance, so the rest has to make sense too
		if ((header.dwSignature == EFS_SIGNATURE) &&

			(header.dwVersion == 0x00000001) &&

			IsEFSArchiveWithinFile(header.dwFileSize, header.dwDirectoryOffset, header.dwNumDirectoryEntries, NULL, dwFileSize - dwFileOffset))
		{
			*lpdwHeaderOffset = dwFileOffset;

			return TRUE;
		}

		dwFileOffset += SECTOR_SIZE;
	}

	return FALSE;
}

// Adds an empty EFS file to the end of a file on disk, which belongs to the handle afterwards. If it fails, the file should be considered damaged, and be deleted.
BOOL CreateEFSFile(
	IN HANDLE hEFSFile,
	OUT EFSFILEHANDLEFORWRITE *pEFSFile
)
{
	assert(hEFSFile != INVALID_HANDLE_VALUE);
	assert(pEFSFile);

	EFSFILEHEADER header;

	ZeroMemory(&header, sizeof(EFSFILEHEADER));

	header.dwSignature = EFS_SIGNATURE;
	header.dwVersion = 0x00000001;
	header.dwFileSize = sizeof(EFSFILEHEADER);
	header.dwDirectoryOffset = 0;
	header.dwNumDirectoryEntries = 0;

	// At the end of the file, where a search finds it
	DWORD dwHeaderOffset, dwBytesWritten;
	dwHeaderOffset = SetFilePointer(hEFSFile, 0, NULL, FILE_END);
	dwHeaderOffset = (dwHeaderOffset + SECTOR_SIZE - 1) & ~(SECTOR_SIZE - 1);

	SetFilePointer(hEFSFile, dwHeaderOffset, NULL, FILE_BEGIN);
	if (!WriteFile(hEFSFile, &header, sizeof(EFSFILEHEADER), &dwBytesWritten, NULL)
		|| (dwBytesWritten != sizeof(EFSFILEHEADER)))
		return FALSE;

	SetEndOfFile(hEFSFile);

	DWORD nNumBytesToAlloc = 32 * sizeof(EFSDIRECTORYENTRY);
	EFSDIRECTORYENTRY *pDirEntries = 
		(EFSDIRECTORYENTRY *)malloc(nNumBytesToAlloc);
	if (!pDirEntries)
		return FALSE;

	ZeroMemory(pDirEntries, nNumBytesToAlloc);

	pEFSFile->hFile = hEFSFile;
	pEFSFile->bModified = FALSE;

	pEFSFile->dwHeaderOffset = dwHeaderOffset;
	pEFSFile->dwInsertPoint = sizeof(EFSFILEHEADER);

	pEFSFile->pDirectory = pDirEntries;
	pEFSFile->nNumDirectoryEntries = 0;
	pEFSFile->nMaxDirectoryEntries = 32;

	return TRUE;
}

BOOL WINAPI MapFileIntoMemoryForRead(
	IN LPCSTR lpszFileName,
	OUT LPCVOID *lplpvFileData,
	OUT LPDWORD lpnFileSize
)
{
	assert(lpszFileName);
	assert(lplpvFileData);
	assert(lpnFileSize);

	HANDLE hFile = CreateFileA(lpszFileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE)
		return FALSE;

	*lpnFileSize = GetFileSize(hFile, NULL);

	// The mapping keeps the file open
	HANDLE hFileMap = CreateFileMappingA(hFile, NULL, PAGE_READONLY, 0, 0, NULL);
	CloseHandle(hFile);
	if (!hFileMap)
		return FALSE;

	*lplpvFileData = MapViewOfFile(hFileMap, FILE_MAP_READ, 0, 0, 0);
	CloseHandle(hFileMap);

	return (*lplpvFileData != NULL);
}

EFSHANDLEFORWRITE WINAPI OpenEFSFileForWrite(
	IN LPCSTR lpszFileName, 
	IN DWORD dwUnused
)
{
	assert(lpszFileName);
	assert(!dwUnused);
	(void)dwUnused;	// Only checked in debug builds

	HANDLE hEFSFile;

	hEFSFile = CreateFileA(lpszFileName, GENERIC_READ | GENERIC_WRITE, 
		FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hEFSFile == INVALID_HANDLE_VALUE)
		return FALSE;

	EFSFILEHANDLEFORWRITE *pFile = (EFSFILEHANDLEFORWRITE *)malloc(sizeof(EFSFILEHANDLEFORWRITE));
	if (pFile)
	{
		ZeroMemory(pFile, sizeof(EFSFILEHANDLEFORWRITE));

		// Adding to an EFS file isn't supported, as a SEMPQ is always made from the stub alone, which has none
		DWORD dwHeaderOffset;
		if (!FindEFSHeader(hEFSFile, &dwHeaderOffset))
		{
			if (CreateEFSFile(hEFSFile, pFile))
				return (EFSHANDLEFORWRITE)pFile;
		}

		free(pFile);
	}

	CloseHandle(hEFSFile);

	return NULL;
}

// Writes the header and the directory, if anything has been added
BOOL SaveEFSFile(
	IN const EFSFILEHANDLEFORWRITE *pEFSFile
)
{
	assert(pEFSFile);
	assert(pEFSFile->hFile != INVALID_HANDLE_VALUE);
	assert(pEFSFile->pDirectory);

	if (!pEFSFile->bModified)
		return TRUE;

	EFSFILEHEADER header;
	DWORD dwDirectorySize = 
		pEFSFile->nNumDirectoryEntries * sizeof(EFSDIRECTORYENTRY), dwBytesWritten;

	// All of it, as its unused end is written to the file too
	ZeroMemory(&header, sizeof(EFSFILEHEADER));

	header.dwSignature = EFS_SIGNATURE;
	header.dwVersion = 0x00000001;

	header.dwFileSize = pEFSFile->dwInsertPoint + dwDirectorySize;

	header.dwDirectoryOffset = pEFSFile->dwInsertPoint;
	header.dwNumDirectoryEntries = pEFSFile->nNumDirectoryEntries;

	SetFilePointer(pEFSFile->hFile, pEFSFile->dwHeaderOffset, NULL, FILE_BEGIN);
	if (!WriteFile(pEFSFile->hFile, &header, sizeof(EFSFILEHEADER), &dwBytesWritten, NULL)
		|| (dwBytesWritten != sizeof(EFSFILEHEADER)))
		return FALSE;

	DWORD dwEndOfArchive;
	if (pEFSFile->nNumDirectoryEntries)
	{
		SetFilePointer(pEFSFile->hFile, pEFSFile->dwInsertPoint + pEFSFile->dwHeaderOffset, NULL, FILE_BEGIN);
		if (!WriteFile(pEFSFile->hFile, pEFSFile->pDirectory, dwDirectorySize, &dwBytesWritten, NULL)
			|| (dwBytesWritten != dwDirectorySize))
			return FALSE;

		dwEndOfArchive = pEFSFile->dwInsertPoint + 
			pEFSFile->dwHeaderOffset + dwDirectorySize;
	}
	else
		dwEndOfArchive = pEFSFile->dwInsertPoint + 
			pEFSFile->dwHeaderOffset;

	SetFilePointer(pEFSFile->hFile, (dwEndOfArchive + FILE_GRANULARITY - 1) & ~(FILE_GRANULARITY - 1), NULL, FILE_BEGIN);
	SetEndOfFile(pEFSFile->hFile);

	return TRUE;
}

BOOL WINAPI CloseEFSFileForWrite(
	IN EFSHANDLEFORWRITE hEFSFile
)
{
	assert(hEFSFile);

	EFSFILEHANDLEFORWRITE *pFile = (EFSFILEHANDLEFORWRITE *)hEFSFile;

	assert(pFile->hFile != INVALID_HANDLE_VALUE);

	BOOL bRetVal = SaveEFSFile(pFile);

	CloseHandle(pFile->hFile);

	free(pFile->pDirectory);
	free(pFile);

	return bRetVal;
}

// The file's place in the directory, or (DWORD)-1 if it isn't there
DWORD FindFileInEFSFile(
	IN const EFSDIRECTORYENTRY *pDirectory,
	IN DWORD dwNumDirectoryEntries,
	IN DWORD dwComponentID,
	IN DWORD dwFileID
)
{
	assert(pDirectory);

	for (DWORD iCurDirEntry = 0; iCurDirEntry < dwNumDirectoryEntries; iCurDirEntry++)
	{
		if (pDirectory[iCurDirEntry].dwComponentID == dwComponentID &&
			pDirectory[iCurDirEntry].dwFileID == dwFileID)
			return iCurDirEntry;
	}

	return (DWORD)-1;
}

// Writes the file's bytes, and where they are and how many to the directory entry
BOOL AddUncompressedToEFSFile(
	EFSFILEHANDLEFORWRITE *pEFSFile,
	HANDLE hFile,
	EFSDIRECTORYENTRY *pDirEntry
)
{
	assert(pEFSFile);
	assert(hFile != INVALID_HANDLE_VALUE);
	assert(pDirEntry);

	DWORD dwFileSize = GetFileSize(hFile, NULL);

	if (!dwFileSize)
	{
		pDirEntry->dwOffset = 0;
		pDirEntry->dwSize = 0;

		return TRUE;
	}

	// Storm looks for an MPQ at every SECTOR_SIZE bytes of a SEMPQ, from its start. A file that's an MPQ, or has one inside at a multiple of SECTOR_SIZE, mustn't start at one of those places, or Storm could take it for the SEMPQ's own MPQ. Skipping a byte moves every such place inside the file off them.
	if ((pEFSFile->dwHeaderOffset + pEFSFile->dwInsertPoint) % SECTOR_SIZE == 0)
		pEFSFile->dwInsertPoint++;

	DWORD dwBufferSize = (std::min)(dwFileSize, (DWORD)(128 << 10));
	LPBYTE lpbyReadBuffer = (LPBYTE)malloc(dwBufferSize);

	if (!lpbyReadBuffer)
		return FALSE;

	BOOL bRetVal = FALSE;
	DWORD dwReadPtr = 0, dwWritePtr = pEFSFile->dwInsertPoint + pEFSFile->dwHeaderOffset, 
		dwRemaining = dwFileSize, dwBlockSize, dwBytesRead;

	while (dwRemaining)
	{
		dwBlockSize = (std::min)(dwRemaining, dwBufferSize);

		SetFilePointer(hFile, dwReadPtr, NULL, FILE_BEGIN);
		if (!ReadFile(hFile, lpbyReadBuffer, dwBlockSize, &dwBytesRead, NULL)
			|| (dwBytesRead < dwBlockSize))
			break;

		SetFilePointer(pEFSFile->hFile, dwWritePtr, NULL, FILE_BEGIN);
		if (!WriteFile(pEFSFile->hFile, lpbyReadBuffer, dwBlockSize, &dwBytesRead, NULL)
			|| (dwBytesRead < dwBlockSize))
			break;

		dwReadPtr += dwBlockSize;
		dwWritePtr += dwBlockSize;

		dwRemaining -= dwBlockSize;
	}

	if (!dwRemaining)
	{
		pDirEntry->dwOffset = pEFSFile->dwInsertPoint;
		pDirEntry->dwSize = dwFileSize;

		bRetVal = TRUE;
	}
	else
	{
		// Go back to where it started
		SetFilePointer(pEFSFile->hFile, pEFSFile->dwHeaderOffset + pEFSFile->dwInsertPoint, NULL, FILE_BEGIN);
		SetEndOfFile(pEFSFile->hFile);

		bRetVal = FALSE;
	}

	free(lpbyReadBuffer);

	return bRetVal;
}

BOOL WINAPI AddToEFSFile(
	IN EFSHANDLEFORWRITE hEFSFile,
	IN LPCSTR lpszFileName,
	IN DWORD dwComponentID,
	IN DWORD dwFileID,
	IN DWORD dwData,
	IN DWORD dwFlags
)
{
	assert(hEFSFile);
	assert(lpszFileName);

	if (dwFlags)
		return FALSE;

	EFSFILEHANDLEFORWRITE *pEFSFile = (EFSFILEHANDLEFORWRITE *)hEFSFile;

	assert(pEFSFile->hFile != INVALID_HANDLE_VALUE);
	assert(pEFSFile->pDirectory);

	// Make room for more
	if (pEFSFile->nNumDirectoryEntries >= pEFSFile->nMaxDirectoryEntries)
	{
		DWORD nNumDirEntriesToAlloc = pEFSFile->nMaxDirectoryEntries * 2,
			nNumBytesToAlloc = nNumDirEntriesToAlloc * sizeof(EFSDIRECTORYENTRY);
		EFSDIRECTORYENTRY *pNewDirectory = (EFSDIRECTORYENTRY *)malloc(nNumBytesToAlloc);

		if (!pNewDirectory)
			return FALSE;

		DWORD nNumBytesToCopy = pEFSFile->nMaxDirectoryEntries * sizeof(EFSDIRECTORYENTRY);
		memcpy(pNewDirectory, pEFSFile->pDirectory, nNumBytesToCopy);
		ZeroMemory((LPBYTE)pNewDirectory + nNumBytesToCopy, nNumBytesToAlloc - nNumBytesToCopy);

		free(pEFSFile->pDirectory);

		pEFSFile->pDirectory = pNewDirectory;
		pEFSFile->nMaxDirectoryEntries = nNumDirEntriesToAlloc;
	}

	HANDLE hFile = CreateFileA(lpszFileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE)
		return FALSE;

	BOOL bRetVal = FALSE;
	// Even if it failed, as it may have written over the directory on disk
	pEFSFile->bModified = TRUE;

	EFSDIRECTORYENTRY *pDirEntry = &pEFSFile->pDirectory[pEFSFile->nNumDirectoryEntries];
	if (AddUncompressedToEFSFile(pEFSFile, hFile, pDirEntry))
	{
		pDirEntry->dwComponentID = dwComponentID;
		pDirEntry->dwFileID = dwFileID;
		pDirEntry->dwData = dwData;
		pDirEntry->dwFlags = 0;

		pEFSFile->dwInsertPoint += pDirEntry->dwSize;
		pEFSFile->nNumDirectoryEntries++;

		bRetVal = TRUE;
	}

	CloseHandle(hFile);

	return bRetVal;
}

BOOL WINAPI FindEFSArchiveEnd(
	IN HANDLE hFile,
	OUT LPDWORD lpdwEnd
)
{
	assert(lpdwEnd);

	DWORD dwHeaderOffset = 0, dwBytesRead = 0;
	EFSFILEHEADER header;
	if (!FindEFSHeader(hFile, &dwHeaderOffset) ||
		SetFilePointer(hFile, dwHeaderOffset, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER ||
		!ReadFile(hFile, &header, sizeof(header), &dwBytesRead, NULL) || dwBytesRead < sizeof(header))
		return FALSE;

	// FindEFSHeader has checked that the archive is within the file, so this can't wrap around
	*lpdwEnd = dwHeaderOffset + header.dwFileSize;
	return TRUE;
}

EFSHANDLEFORREAD WINAPI GetEFSHandleFromMappedFile(
	IN const BYTE *lpbyFileData, 
	IN DWORD dwFileSize
)
{
	assert(lpbyFileData);
	assert(dwFileSize);

	// It's up to the caller that the memory is there, for all of dwFileSize

	DWORD dwFileOffset = 0;
	EFSFILEHEADER *pHeader;
	while (dwFileOffset + sizeof(EFSFILEHEADER) < dwFileSize)
	{
		pHeader = (EFSFILEHEADER *)(lpbyFileData + dwFileOffset);

		const ULONGLONG nBytesFromHeader = dwFileSize - dwFileOffset;
		if ((pHeader->dwSignature == EFS_SIGNATURE) &&

			(pHeader->dwVersion == 0x00000001) &&

			IsEFSArchiveWithinFile(pHeader->dwFileSize, pHeader->dwDirectoryOffset, pHeader->dwNumDirectoryEntries, NULL, nBytesFromHeader))
		{
			EFSDIRECTORYENTRY *pDirectory = (EFSDIRECTORYENTRY *)(lpbyFileData + dwFileOffset + pHeader->dwDirectoryOffset);

			if (IsEFSArchiveWithinFile(pHeader->dwFileSize, pHeader->dwDirectoryOffset, pHeader->dwNumDirectoryEntries, pDirectory, nBytesFromHeader))
				return (EFSHANDLEFORREAD)(pHeader);
		}

		dwFileOffset += SECTOR_SIZE;
	}

	return NULL;
}

BOOL WINAPI LookupEFSFile(
	IN EFSHANDLEFORREAD hEFSFile,
	IN DWORD dwComponentID,
	IN DWORD dwFileID,
	OUT LPCVOID *lplpvFileData,
	OUT LPDWORD lpdwFileSize,
	OUT OPTIONAL LPDWORD lpdwFileData
)
{
	assert(hEFSFile);
	assert(lplpvFileData);
	assert(lpdwFileSize);

	EFSFILEHEADER *pEFSHeader = (EFSFILEHEADER *)hEFSFile;

	if (!pEFSHeader->dwNumDirectoryEntries)
		return FALSE;

	EFSDIRECTORYENTRY *pDirectory = (EFSDIRECTORYENTRY *)((LPBYTE)pEFSHeader + pEFSHeader->dwDirectoryOffset);

	DWORD iDirEntry = FindFileInEFSFile(pDirectory, pEFSHeader->dwNumDirectoryEntries, dwComponentID, dwFileID);
	if (iDirEntry == (DWORD)-1)
		return FALSE;

	*lplpvFileData = (LPVOID)((LPBYTE)pEFSHeader + pDirectory[iDirEntry].dwOffset);
	*lpdwFileSize = pDirectory[iDirEntry].dwSize;

	if (lpdwFileData)
		*lpdwFileData = pDirectory[iDirEntry].dwData;

	return TRUE;
}

BOOL WINAPI ExtractEFSFile(
	IN EFSHANDLEFORREAD hEFSFile,
	IN DWORD dwComponentID,
	IN DWORD dwFileID,
	IN LPCSTR lpszFileName
)
{
	assert(lpszFileName);

	LPCVOID lpvFileData;
	DWORD dwFileSize;
	if (!LookupEFSFile(hEFSFile, dwComponentID, dwFileID, &lpvFileData, &dwFileSize, NULL))
		return FALSE;

	HANDLE hOutFile = CreateFileA(lpszFileName, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	if (hOutFile == INVALID_HANDLE_VALUE)
		return FALSE;

	BOOL bRetVal = FALSE;

	DWORD dwBytesRead;
	if (WriteFile(hOutFile, lpvFileData, dwFileSize, &dwBytesRead, NULL)
		&& (dwBytesRead == dwFileSize))
	{
		SetEndOfFile(hOutFile);

		bRetVal = TRUE;
	}

	CloseHandle(hOutFile);

	if (!bRetVal)
		DeleteFileA(lpszFileName);

	return bRetVal;
}

BOOL WINAPI ExtractTempEFSFile(
	IN EFSHANDLEFORREAD hEFSFile,
	IN DWORD dwComponentID,
	IN DWORD dwFileID,
	OUT LPSTR lpszOutFileName
)
{
	assert(hEFSFile);
	assert(lpszOutFileName);

	char szTempDir[MAX_PATH + 1], szTempFileName[MAX_PATH + 1];
	if (!GetTemporaryFolder(szTempDir) ||
		!GetTempFileNameA(szTempDir, "Embedded", 0, szTempFileName))
		return FALSE;

	if (!ExtractEFSFile(hEFSFile, dwComponentID, dwFileID, szTempFileName))
		return FALSE;

	if (!AddTempFileToList(szTempFileName))
	{
		DeleteFileA(szTempFileName);

		return FALSE;
	}

	strcpy(lpszOutFileName, szTempFileName);

	return TRUE;
}

DWORD WINAPI GetNumEFSFiles(
	IN EFSHANDLEFORREAD hEFSFile
)
{
	assert(hEFSFile);

	EFSFILEHEADER *pEFSHeader = (EFSFILEHEADER *)hEFSFile;

	return pEFSHeader->dwNumDirectoryEntries;
}

BOOL WINAPI EnumEFSFiles(
	IN EFSHANDLEFORREAD hEFSFile,
	IN DWORD dwEFSFileIndex,
	OUT LPDWORD lpdwComponentID,
	OUT LPDWORD lpdwFileID,
	OUT OPTIONAL LPDWORD lpdwData,
	OUT OPTIONAL LPDWORD lpdwFileSize
)
{
	assert(hEFSFile);
	assert(lpdwComponentID);
	assert(lpdwFileID);

	EFSFILEHEADER *pEFSHeader = (EFSFILEHEADER *)hEFSFile;

	if (dwEFSFileIndex >= pEFSHeader->dwNumDirectoryEntries)
		return FALSE;

	EFSDIRECTORYENTRY *pDirectory = (EFSDIRECTORYENTRY *)((LPBYTE)pEFSHeader + pEFSHeader->dwDirectoryOffset),
		*pDirEntry = &pDirectory[dwEFSFileIndex];

	*lpdwComponentID = pDirEntry->dwComponentID;
	*lpdwFileID = pDirEntry->dwFileID;

	if (lpdwData)
		*lpdwData = pDirEntry->dwData;

	if (lpdwFileSize)
		*lpdwFileSize = pDirEntry->dwSize;

	return TRUE;
}
