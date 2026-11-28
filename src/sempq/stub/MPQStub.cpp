/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <shlwapi.h>
#include <QResource.h>
#include "resource.h"
#include "../../common/FunctionCast.h"
#include "../SEMPQData.h"
#include "../../core/PatcherApi.h"
#include "../../core/LaunchPaths.h"
#include "../../core/ModuleNames.h"
#include "../../core/PatcherFlags.h"
#include "../../core/GameReports.h"
#include <map>
#include <set>
#include <string>
#include <vector>

// Get the stub data in fully usable in-memory form
BOOL FindStubData(OUT STUBDATA *lpStubData, OUT LPDWORD lpdwDataSize)
{
	assert(lpStubData);
	assert(lpdwDataSize);

	STUBDATA *lpStubDataPtr;
	if (!LookupResource(NULL, "STUBDATA", "BIN", (LPCVOID *)&lpStubDataPtr, lpdwDataSize))
		return FALSE;
	
	// Quick sanity check
	if (*lpdwDataSize != STUBDATASIZE ||
		lpStubDataPtr->cbSize < sizeof(STUBDATA))
		return FALSE;

	memcpy(lpStubData, lpStubDataPtr, *lpdwDataSize);

	// Adjust PATCHTARGETEX pointers
	lpStubData->patchTarget.lpszRegistryKey += (UINT_PTR)&lpStubData->patchTarget;
	lpStubData->patchTarget.lpszRegistryValue += (UINT_PTR)&lpStubData->patchTarget;

	lpStubData->patchTarget.lpszTargetPath += (UINT_PTR)&lpStubData->patchTarget;
	lpStubData->patchTarget.lpszTargetFileName += (UINT_PTR)&lpStubData->patchTarget;
	lpStubData->patchTarget.lpszSpawnFileName += (UINT_PTR)&lpStubData->patchTarget;

	lpStubData->patchTarget.lpszArguments += (UINT_PTR)&lpStubData->patchTarget;

	return TRUE;
}

// Reads the patch target's registry value under one root, and checks that it's what it's meant to be: the program itself, or the folder it's in
static BOOL ReadTargetFromRegistry(IN HKEY hRoot, IN const PATCHTARGETEX &patchTarget, OUT LPSTR lpszValue, IN DWORD nValueSize)
{
	HKEY hKey;
	if (RegOpenKeyEx(hRoot, patchTarget.lpszRegistryKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
		return FALSE;

	// Room is left for the end of the text, which the registry needn't have stored
	DWORD dwValueType = REG_NONE, dwValueSize = nValueSize - 1;
	const LONG nResult = RegQueryValueEx(hKey, patchTarget.lpszRegistryValue, NULL, &dwValueType, (LPBYTE)lpszValue, &dwValueSize);
	RegCloseKey(hKey);

	if (nResult != ERROR_SUCCESS || (dwValueType != REG_SZ && dwValueType != REG_EXPAND_SZ))
		return FALSE;
	lpszValue[dwValueSize] = '\0';

	if (patchTarget.bValueIsFileName)
		return PathFileExists(lpszValue) && !PathIsDirectory(lpszValue);
	return PathIsDirectory(lpszValue) != FALSE;
}

// Locates the actual patch target path and spawn path based on the info in the PATCHTARGETEX
BOOL LocatePatchTarget(IN PATCHTARGETEX &patchTarget, OUT LPSTR lpszSpawnPath, OUT LPSTR lpszTargetPath)
{
	char szSpawnPath[MAX_PATH + 1];
	char szTargetPath[MAX_PATH + 1];

	// First off, see if it uses the registry or drive paths
	if (patchTarget.bUseRegistry)
	{
		char szValue[MAX_PATH + 1];

		// First try under HKEY_CURRENT_USER, then HKEY_LOCAL_MACHINE
		BOOL bFoundRegKey = ReadTargetFromRegistry(HKEY_CURRENT_USER, patchTarget, szValue, sizeof(szValue))
			|| ReadTargetFromRegistry(HKEY_LOCAL_MACHINE, patchTarget, szValue, sizeof(szValue));

		if (!bFoundRegKey)
			return FALSE;

		// Okay, we found the registry key. Now let's find the file we're looking for
		// If the key isn't the full path, we need to append the filenames
		LPCSTR lpszSpawnFile = patchTarget.bValueIsFileName ? NULL : patchTarget.lpszSpawnFileName;
		LPCSTR lpszTargetFile = patchTarget.bValueIsFileName ? NULL : patchTarget.lpszTargetFileName;
		if (!patchTarget.bValueIsFileName && !lpszTargetFile)	// If it's NULL, it's same as spawn
			lpszTargetFile = patchTarget.lpszSpawnFileName;

		if (!joinPath(szValue, lpszSpawnFile, szSpawnPath, sizeof(szSpawnPath)) ||
			!joinPath(szValue, lpszTargetFile, szTargetPath, sizeof(szTargetPath)))
			return FALSE;
	}
	else
	{
		// It doesn't use the registry, so the program is in the folder given. One given as a relative path is taken from the SEMPQ's own folder, rather than whichever folder it was started in, so a mod can be put in the game's folder and name the game alone.
		LPCSTR lpszTargetFile = patchTarget.lpszTargetFileName ? patchTarget.lpszTargetFileName : patchTarget.lpszSpawnFileName;	// If it's NULL, it's same as spawn

		char szOwnFolder[MAX_PATH + 1] = "";
		const DWORD nOwnPath = GetModuleFileNameA(NULL, szOwnFolder, MAX_PATH);
		if (!nOwnPath || nOwnPath >= MAX_PATH)
			return FALSE;
		PathRemoveFileSpecA(szOwnFolder);
		const std::string folder = pathFromFolder(patchTarget.lpszTargetPath, szOwnFolder);

		if (!joinPath(folder.c_str(), patchTarget.lpszSpawnFileName, szSpawnPath, sizeof(szSpawnPath)) ||
			!joinPath(folder.c_str(), lpszTargetFile, szTargetPath, sizeof(szTargetPath)))
			return FALSE;
	}

	// Verify the paths are correct
	if (!PathFileExists(szTargetPath) || !PathFileExists(szSpawnPath))
		return FALSE;

	// Return whatever information is requested
	if (lpszSpawnPath)
		strcpy(lpszSpawnPath, szSpawnPath);
	if (lpszTargetPath)
		strcpy(lpszTargetPath, szTargetPath);

	return TRUE;
}

// The folder plugins' modules are unpacked into under their own names, and what's in it, so it can all be deleted afterwards
struct UNPACKFOLDER
{
	std::string path;					// Empty until it's made
	std::vector<std::string> files;		// In the order they were unpacked
	std::vector<std::string> folders;	// In the order they were made, the folder itself first
	std::set<std::string> usedPaths;	// For ModuleUnpackPath
};

// Makes a folder, if it isn't there yet, and remembers it to delete
static BOOL MakeFolder(IN const std::string &path, IN OUT UNPACKFOLDER &folder)
{
	if (CreateDirectoryA(path.c_str(), NULL))
	{
		folder.folders.push_back(path);
		return TRUE;
	}
	return GetLastError() == ERROR_ALREADY_EXISTS;
}

// Unpacks a module under its name, in a folder for its plugin. Returns FALSE if it can't, and it should be unpacked under a temporary name instead.
static BOOL UnpackNamed(IN EFSHANDLEFORREAD hEFSFile, IN ModuleKey key, IN const std::string &name, IN OUT UNPACKFOLDER &folder, OUT LPSTR lpszFileName)
{
	if (folder.path.empty())
	{
		char szTempDir[MAX_PATH], szPath[MAX_PATH];
		// GetTempFileName makes a file with a unique name, which becomes the folder
		if (!GetTempPathA(sizeof(szTempDir), szTempDir) || !GetTempFileNameA(szTempDir, "MQD", 0, szPath))
			return FALSE;
		DeleteFileA(szPath);
		if (!MakeFolder(szPath, folder))
			return FALSE;
		folder.path = szPath;
	}

	const std::string path = ModuleUnpackPath(folder.path, key, name, folder.usedPaths);
	if (path.size() >= MAX_PATH)
		return FALSE;

	// The plugin's folder, and the module's own if its name was used already
	for (size_t slash = path.find('\\', folder.path.size() + 1); slash != std::string::npos; slash = path.find('\\', slash + 1))
	{
		if (!MakeFolder(path.substr(0, slash), folder))
			return FALSE;
	}

	if (!ExtractEFSFile(hEFSFile, key.first, key.second, path.c_str()))
		return FALSE;
	folder.files.push_back(path);
	strcpy(lpszFileName, path.c_str());
	return TRUE;
}

// Deletes what UnpackAuxFiles unpacked under modules' names
static void DeleteUnpackFolder(IN const UNPACKFOLDER &folder)
{
	for (size_t i = 0; i < folder.files.size(); i++)
		DeleteFileA(folder.files[i].c_str());
	for (size_t i = folder.folders.size(); i > 0; i--)
		RemoveDirectoryA(folder.folders[i - 1].c_str());
}

// The patcher DLL expects all modules to already exist in files on the hard drive. While this may seem wasteful, there is reason to it; while plugins may not require this for all of their modules, Windows will definitely require at least the DLLs to be loaded to be extracted, so we might as well just do it all now.
// Plugins' modules are unpacked under their own names, each plugin's into a folder of its own, if the SEMPQ has their names, so that a plugin finds DLLs of its own beside it. Others get temporary names. lpnModules receives how many modules there are, without the list of names.
BOOL UnpackAuxFiles(IN EFSHANDLEFORREAD hEFSFile, IN MPQDRAFTPLUGINMODULE *pAuxModules, IN DWORD dwNumAuxFiles, OUT LPSTR lpszDLLFileName, OUT LPDWORD lpnModules, IN OUT UNPACKFOLDER &folder)
{
	assert(hEFSFile);
	assert(pAuxModules);
	assert(lpszDLLFileName);

	BOOL bFoundDLL = FALSE;

	// The modules' names. Ones that could lead out of the folder are left out.
	std::map<ModuleKey, std::string> names;
	LPCVOID lpNames = NULL;
	DWORD nNamesSize = 0;
	if (LookupEFSFile(hEFSFile, MPQDRAFT_COMPONENT, MPQDRAFT_NAMES_MODULE, &lpNames, &nNamesSize, NULL))
		names = ParseModuleNames(std::string((const char *)lpNames, nNamesSize));

	DWORD nModules = 0;
	for (DWORD iCurFile = 0; iCurFile < dwNumAuxFiles; iCurFile++)
	{
		DWORD dwComponentID, dwFileID, dwFileData;
		char szFileName[MAX_PATH + 1];

		if (!EnumEFSFiles(hEFSFile, iCurFile, &dwComponentID, &dwFileID, &dwFileData, NULL))
			return FALSE;
		if (dwComponentID == MPQDRAFT_COMPONENT && dwFileID == MPQDRAFT_NAMES_MODULE)
			continue;

		// Extract the module
		const ModuleKey key(dwComponentID, dwFileID);
		std::map<ModuleKey, std::string>::const_iterator name = names.find(key);
		if ((name == names.end() || !UnpackNamed(hEFSFile, key, name->second, folder, szFileName))
			&& !ExtractTempEFSFile(hEFSFile, dwComponentID, dwFileID, szFileName))
			return FALSE;

		// Pass the module info back to the caller
		const DWORD iCurModule = nModules++;
		*lpnModules = nModules;
		pAuxModules[iCurModule].dwComponentID = dwComponentID;
		pAuxModules[iCurModule].dwModuleID = dwFileID;
		strcpy(pAuxModules[iCurModule].szModuleFileName, szFileName);
		pAuxModules[iCurModule].bExecute = (dwFileData != 0) ? TRUE : FALSE;

		// Check if it's the MPQDraft DLL
		if ((dwComponentID == MPQDRAFT_COMPONENT) &&
			(dwFileID == MPQDRAFTDLL_MODULE))
		{
			strcpy(lpszDLLFileName, szFileName);

			bFoundDLL = TRUE;
		}
	}

	if (bFoundDLL)
		return TRUE;
	else
		return FALSE;
}

// Get the EFS file in the SEMPQ
BOOL FindEFSFile(IN LPCSTR lpSEMPQPath, OUT LPVOID *lplpvSEMPQMapping, OUT EFSHANDLEFORREAD &hEFSFile)
{
	assert(lpSEMPQPath);

	// Open the SEMPQ. We can't pull it directly out of memory for various reasons.
	HANDLE hSEMPQ = CreateFile(lpSEMPQPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hSEMPQ == INVALID_HANDLE_VALUE)
		return FALSE;

	// Map the SEMPQ into memory (yes, it is kinda strange to have two copies in memory), up to the end of
	// the embedded files. The MPQ after them would need a free block of address space as large as itself.
	DWORD dwSEMPQSize = 0;
	if (!FindEFSArchiveEnd(hSEMPQ, &dwSEMPQSize))
	{
		CloseHandle(hSEMPQ);
		return FALSE;
	}
	HANDLE hSEMPQMapping = CreateFileMapping(hSEMPQ, NULL, PAGE_READONLY, 0, dwSEMPQSize, NULL);

	CloseHandle(hSEMPQ);
	if (!hSEMPQMapping)
		return FALSE;

	LPVOID lpvSEMPQMapping = MapViewOfFile(hSEMPQMapping, FILE_MAP_READ, 0, 0, dwSEMPQSize);

	CloseHandle(hSEMPQMapping);
	if (!lpvSEMPQMapping)
		return FALSE;

	// Finally, find the EFS file
	hEFSFile = GetEFSHandleFromMappedFile((LPBYTE)lpvSEMPQMapping, dwSEMPQSize);
	if (hEFSFile)
	{
		*lplpvSEMPQMapping = lpvSEMPQMapping;
		return TRUE;
	}
	else
	{
		UnmapViewOfFile(lpvSEMPQMapping);
		return FALSE;
	}
}

// Shows why the patch failed, from what was reported, which is in UTF-8, under the SEMPQ's name, which is in the system code page: the patcher's own reasons as they are, and then the plugins'. If nothing was reported, only that it failed, unless a plugin stopped the game, which has then said why itself.
static void ShowPatchProblem(IN const std::vector<GameReport> &reports, IN BOOL bPatched, IN BOOL bStoppedByPlugin, IN LPCSTR lpszTitle)
{
	const std::string ownErrors = describeOwnErrors(reports), pluginErrors = describePluginErrors(reports);
	std::string problem = ownErrors;
	if (!pluginErrors.empty())
	{
		if (!problem.empty())
			problem += "\n\n";
		problem += (bStoppedByPlugin ? "A plugin stopped the game from starting:\n\n" : "A plugin reported a problem in the game:\n\n") + pluginErrors;
	}
	if (problem.empty() && !bPatched && !bStoppedByPlugin)
		problem = "The patch was unsuccessful.";
	if (problem.empty())
		return;

	std::wstring text(problem.size() + 1, L'\0'), title(strlen(lpszTitle) + 1, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, problem.c_str(), -1, &text[0], (int)text.size());
	MultiByteToWideChar(CP_ACP, 0, lpszTitle, -1, &title[0], (int)title.size());
	MessageBoxW(NULL, text.c_str(), title.c_str(), MB_OK | MB_ICONEXCLAMATION);
}

int APIENTRY WinMain(HINSTANCE /*hInstance*/,
                     HINSTANCE /*hPrevInstance*/,
                     LPSTR     /*lpCmdLine*/,
                     int       /*nCmdShow*/)
{
	QResourceInitialize();

	// First of all, fish the stub data out
	char stubDataBuffer[STUBDATASIZE];
	STUBDATA *lpStubData = (STUBDATA *)&stubDataBuffer;
	DWORD dwStubDataSize;

	if (!FindStubData(lpStubData, &dwStubDataSize))
	{
		MessageBox(NULL, "Unable to perform the patch. This SEMPQ is corrupted.", 
			"Self-Executing MPQ", MB_OK | MB_ICONSTOP);

		return 1;
	}

	// Get the myriad of paths we're going to need to do this
	char szMPQPath[MAX_PATH + 1], szDLLPath[MAX_PATH + 1], 
		szTargetPath[MAX_PATH + 1], szSpawnPath[MAX_PATH + 1],
		szMessage[MAX_PATH + 1], szCurrentDir[MAX_PATH + 1],
		szSpawnDir[MAX_PATH + 1];
	LPCSTR lpszMPQNames = szMPQPath;

	// Get the name of the SEMPQ
	GetModuleFileName(NULL, szMPQPath, MAX_PATH);

	// Get the "MPQDraft" directory, which is really the directory we're in now
	GetModuleFileName(NULL, szCurrentDir, MAX_PATH);
	PathRemoveFileSpec(szCurrentDir);

	// Find the patch target and its paths
	if (!LocatePatchTarget(lpStubData->patchTarget, szSpawnPath, szTargetPath))
	{
		sprintf(szMessage, "Unable to locate the target to patch.");
		MessageBox(NULL, szMessage, lpStubData->szCustomName, MB_OK | MB_ICONSTOP);

		return 1;
	}

	// Get the startup directory - the directory of the program to start, as when it's started on its own, and as MPQDraft starts it
	strcpy(szSpawnDir, szSpawnPath);
	PathRemoveFileSpec(szSpawnDir);

	std::string commandLine = buildCommandLine(szTargetPath, lpStubData->patchTarget.lpszArguments);

	BOOL bCorrupted = TRUE;

	// Find the EFS file
	LPVOID lpvSEMPQMapping = NULL;
	EFSHANDLEFORREAD hEFSFile = NULL;
	if (FindEFSFile(szMPQPath, &lpvSEMPQMapping, hEFSFile))
	{
		// Get the number of modules, allocate the array for them
		DWORD nNumAuxFiles = GetNumEFSFiles(hEFSFile), nModules = 0;
		MPQDRAFTPLUGINMODULE *pAuxModules = NULL;
		UNPACKFOLDER unpackFolder;
		if (nNumAuxFiles && (pAuxModules = new MPQDRAFTPLUGINMODULE[nNumAuxFiles]))
		{
			// Unpack the modules
			if (UnpackAuxFiles(hEFSFile, pAuxModules, nNumAuxFiles, szDLLPath, &nModules, unpackFolder))
			{
				// Finally, do the patch
				STARTUPINFO si;
				GetStartupInfo(&si);

				HMODULE hDLL = LoadLibrary(szDLLPath);
				MPQDraftPatcherPtr MPQDraftPatcher = hDLL ? FunctionCast<MPQDraftPatcherPtr>(GetProcAddress(hDLL, "MPQDraftPatcher")) : NULL;
				if (!MPQDraftPatcher)
				{
					// The SEMPQ unpacked it a moment ago, so something has removed or blocked it since
					MessageBox(NULL, "Unable to perform the patch: MPQDraft's patcher could not be loaded. Antivirus software may have removed or blocked it.",
						lpStubData->szCustomName, MB_OK | MB_ICONSTOP);

					if (hDLL)
						FreeLibrary(hDLL);
					delete [] pAuxModules;
					DeleteUnpackFolder(unpackFolder);
					UnmapViewOfFile(lpvSEMPQMapping);
					DeleteTemporaryFiles();
					QResourceDestroy();
					return 1;
				}

				// Determine MPQ count and names based on whether this SEMPQ has an embedded MPQ
				DWORD nPatchMPQs = lpStubData->bHasMPQ ? 1 : 0;
				LPCSTR *lplpszMPQNames = lpStubData->bHasMPQ ? &lpszMPQNames : NULL;

				// The errors the plugins report in the game are shown once it has ended
				const std::string reportFile = startCollectingGameReports(hDLL);

				const BOOL bPatched = MPQDraftPatcher(szSpawnPath, &commandLine[0], NULL,
					NULL, FALSE, 0, NULL, szSpawnDir, &si,
					lpStubData->patchTarget.grfFlags, szCurrentDir,
					szTargetPath,lpStubData->patchTarget.nShuntCount, nPatchMPQs,
					nModules, lplpszMPQNames, pAuxModules);
				// A plugin refused the game's program, or stopped the game, while preparing for it or as it started. The error code is read before anything else is called.
				const BOOL bStoppedByPlugin = !bPatched && GetLastError() == ERROR_CANCELLED;

				// Why the patch failed, if it did, is among what was reported. A plugin only reports before the game starts if it stops it.
				const std::vector<GameReport> reports = finishCollectingGameReports(hDLL, reportFile);
				ShowPatchProblem(reports, bPatched, bStoppedByPlugin, lpStubData->szCustomName);

				// Windows won't delete it while it's loaded
				FreeLibrary(hDLL);

				bCorrupted = FALSE;
			}

			delete [] pAuxModules;
		}
		DeleteUnpackFolder(unpackFolder);

		UnmapViewOfFile(lpvSEMPQMapping);
	}

	// We're all done with the patch, now we need to clean up after ourselves. Nobody (especially not me) likes it when you forget to remove your temp files from their computer.
	DeleteTemporaryFiles();

	QResourceDestroy();

	if (bCorrupted)
	{
		MessageBox(NULL, "Unable to perform the patch. This SEMPQ is corrupted.", 
			lpStubData->szCustomName, MB_OK | MB_ICONEXCLAMATION);
		return 1;
	}

	return 0;
}
