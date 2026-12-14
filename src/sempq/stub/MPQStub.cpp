/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <shlwapi.h>
#include "common/QResource.h"
#include "sempq/stub/resource.h"
#include "common/FunctionCast.h"
#include "sempq/SEMPQData.h"
#include "core/GameLauncher.h"
#include "core/LaunchPaths.h"
#include "core/ModuleNames.h"
#include "core/PatcherFlags.h"
#include "core/GameReports.h"
#include <map>
#include <set>
#include <string>
#include <vector>

// The SEMPQ's settings, from its own resource. False if it's missing or damaged.
static BOOL FindStubData(OUT StubSettings &settings)
{
	LPCVOID lpvStubData;
	DWORD dwDataSize;
	return LookupResource(NULL, "STUBDATA", "BIN", &lpvStubData, &dwDataSize) && unpackStubData(lpvStubData, dwDataSize, settings);
}

// Reads the patch target's registry value under one root, and checks that it's what it's meant to be: the program itself, or the folder it's in
static BOOL ReadTargetFromRegistry(IN HKEY hRoot, IN const StubSettings &settings, OUT LPSTR lpszValue, IN DWORD nValueSize)
{
	HKEY hKey;
	if (RegOpenKeyExA(hRoot, settings.registryKey.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS)
		return FALSE;

	// Room is left for the end of the text, which the registry needn't have stored
	DWORD dwValueType = REG_NONE, dwValueSize = nValueSize - 1;
	const LONG nResult = RegQueryValueExA(hKey, settings.registryValue.c_str(), NULL, &dwValueType, (LPBYTE)lpszValue, &dwValueSize);
	RegCloseKey(hKey);

	if (nResult != ERROR_SUCCESS || (dwValueType != REG_SZ && dwValueType != REG_EXPAND_SZ))
		return FALSE;
	lpszValue[dwValueSize] = '\0';

	if (settings.valueIsFileName)
		return PathFileExistsA(lpszValue) && !PathIsDirectoryA(lpszValue);
	return PathIsDirectoryA(lpszValue) != FALSE;
}

// Locates the actual patch target path and spawn path based on the SEMPQ's settings
static BOOL LocatePatchTarget(IN const StubSettings &settings, OUT LPSTR lpszSpawnPath, OUT LPSTR lpszTargetPath)
{
	char szSpawnPath[MAX_PATH + 1];
	char szTargetPath[MAX_PATH + 1];

	// First off, see if it uses the registry or drive paths
	if (settings.useRegistry)
	{
		char szValue[MAX_PATH + 1];

		// First try under HKEY_CURRENT_USER, then HKEY_LOCAL_MACHINE
		BOOL bFoundRegKey = ReadTargetFromRegistry(HKEY_CURRENT_USER, settings, szValue, sizeof(szValue))
			|| ReadTargetFromRegistry(HKEY_LOCAL_MACHINE, settings, szValue, sizeof(szValue));

		if (!bFoundRegKey)
			return FALSE;

		// Okay, we found the registry key. Now let's find the file we're looking for
		// If the key isn't the full path, we need to append the filenames
		LPCSTR lpszSpawnFile = settings.valueIsFileName ? NULL : settings.spawnFileName.c_str();
		LPCSTR lpszTargetFile = settings.valueIsFileName ? NULL : settings.targetFileName.c_str();
		if (!settings.valueIsFileName && !*lpszTargetFile)	// If it's empty, it's the same as spawn
			lpszTargetFile = settings.spawnFileName.c_str();

		if (!joinPath(szValue, lpszSpawnFile, szSpawnPath, sizeof(szSpawnPath)) ||
			!joinPath(szValue, lpszTargetFile, szTargetPath, sizeof(szTargetPath)))
			return FALSE;
	}
	else
	{
		// It doesn't use the registry, so the program is in the folder given. One given as a relative path is taken from the SEMPQ's own folder, rather than whichever folder it was started in, so a mod can be put in the game's folder and name the game alone.
		LPCSTR lpszTargetFile = !settings.targetFileName.empty() ? settings.targetFileName.c_str() : settings.spawnFileName.c_str();	// If it's empty, it's the same as spawn

		char szOwnFolder[MAX_PATH + 1] = "";
		const DWORD nOwnPath = GetModuleFileNameA(NULL, szOwnFolder, MAX_PATH);
		if (!nOwnPath || nOwnPath >= MAX_PATH)
			return FALSE;
		PathRemoveFileSpecA(szOwnFolder);
		const std::string folder = pathFromFolder(settings.targetFolder, szOwnFolder);

		if (!joinPath(folder.c_str(), settings.spawnFileName.c_str(), szSpawnPath, sizeof(szSpawnPath)) ||
			!joinPath(folder.c_str(), lpszTargetFile, szTargetPath, sizeof(szTargetPath)))
			return FALSE;

		// A launcher, such as Diablo II's, without its game beside it is patched itself, as MPQDraft patches it. The SEMPQ names the game whether or not its maker had it.
		if (!PathFileExistsA(szTargetPath) && PathFileExistsA(szSpawnPath))
			strcpy(szTargetPath, szSpawnPath);
	}

	// Verify the paths are correct
	if (!PathFileExistsA(szTargetPath) || !PathFileExistsA(szSpawnPath))
		return FALSE;

	// Return whatever information is requested
	if (lpszSpawnPath)
		strcpy(lpszSpawnPath, szSpawnPath);
	if (lpszTargetPath)
		strcpy(lpszTargetPath, szTargetPath);

	return TRUE;
}

// The folder plugins' modules are unpacked into under their own names, which is the run's temporary folder, and what's in it, so it can all be deleted afterwards
struct UNPACKFOLDER
{
	std::string path;					// Empty until it's made
	std::vector<std::string> files;		// In the order they were unpacked
	std::vector<std::string> folders;	// The plugins' folders in it, in the order they were made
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
		// The run's own folder, which DeleteTemporaryFiles deletes, or a later run if something in it is still in use
		char szPath[MAX_PATH + 1];
		if (!GetTemporaryFolder(szPath))
			return FALSE;
		folder.path = szPath;
	}

	const std::string path = ModuleUnpackPath(folder.path, key, name, folder.usedPaths);
	if (path.size() >= MAX_PATH)
		return FALSE;

	// The plugin's folder, and the module's own if its name was used already. Only before the name, whose letters may have a second byte that looks like a backslash.
	const size_t nameStart = path.size() - name.size();
	for (size_t slash = path.find('\\', folder.path.size() + 1); slash != std::string::npos && slash < nameStart; slash = path.find('\\', slash + 1))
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
	HANDLE hSEMPQ = CreateFileA(lpSEMPQPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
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
	HANDLE hSEMPQMapping = CreateFileMappingA(hSEMPQ, NULL, PAGE_READONLY, 0, dwSEMPQSize, NULL);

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

/*
	For plugin authors' tests of the player's side, MPQDRAFT_SEMPQ_MESSAGES names a file that the SEMPQ writes each message to that it would otherwise show, so that nothing has to close a message box. The file is emptied as the SEMPQ starts, so it only has this run's messages, and is UTF-8, with Windows line ends and an empty line after each message. Whether the game was patched is in the exit code, as without it. If the file can't be written, the messages are shown.
*/
static std::string g_messageFile;

static void StartMessageFile()
{
	char szFile[MAX_PATH + 1];
	const DWORD nFile = GetEnvironmentVariableA("MPQDRAFT_SEMPQ_MESSAGES", szFile, sizeof(szFile));
	if (!nFile || nFile >= sizeof(szFile))
		return;

	FILE *pFile = fopen(szFile, "wb");
	if (pFile && fclose(pFile) == 0)
		g_messageFile = szFile;
}

// Shows a message, in UTF-8, under a title in the system code page, or writes it to the file MPQDRAFT_SEMPQ_MESSAGES names
static void ShowMessage(IN const std::string &message, IN LPCSTR lpszTitle, IN UINT uType)
{
	FILE *pFile = g_messageFile.empty() ? NULL : fopen(g_messageFile.c_str(), "ab");
	if (pFile)
	{
		std::string text;
		for (size_t i = 0; i < message.size(); i++)
		{
			if (message[i] == '\n' && (i == 0 || message[i - 1] != '\r'))
				text += '\r';
			text += message[i];
		}
		text += "\r\n\r\n";
		const bool bWritten = fwrite(text.data(), 1, text.size(), pFile) == text.size();
		if (fclose(pFile) == 0 && bWritten)
			return;
	}

	std::wstring text(message.size() + 1, L'\0'), title(strlen(lpszTitle) + 1, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, message.c_str(), -1, &text[0], (int)text.size());
	MultiByteToWideChar(CP_ACP, 0, lpszTitle, -1, &title[0], (int)title.size());
	MessageBoxW(NULL, text.c_str(), title.c_str(), MB_OK | uType);
}

// Shows why the patch failed, from what was reported, under the SEMPQ's name
static void ShowPatchProblem(IN const GameLauncher &launcher, IN LPCSTR lpszTitle)
{
	const std::string problem = describeLaunchProblem(launcher.outcome(), launcher.reports());
	if (!problem.empty())
		ShowMessage(problem, lpszTitle, MB_ICONEXCLAMATION);
}

int APIENTRY WinMain(HINSTANCE /*hInstance*/,
                     HINSTANCE /*hPrevInstance*/,
                     LPSTR     /*lpCmdLine*/,
                     int       /*nCmdShow*/)
{
	QResourceInitialize();
	StartMessageFile();
	// Such as the patcher DLL, if a program the game started was still running when an earlier run ended
	DeleteLeftoverTemporaryFiles();

	// First of all, fish the stub data out
	StubSettings settings;
	if (!FindStubData(settings))
	{
		ShowMessage("Unable to perform the patch. This SEMPQ is corrupted.", "Self-Executing MPQ", MB_ICONSTOP);

		return 1;
	}

	// Get the myriad of paths we're going to need to do this
	char szMPQPath[MAX_PATH + 1], szDLLPath[MAX_PATH + 1], 
		szTargetPath[MAX_PATH + 1], szSpawnPath[MAX_PATH + 1];

	// Get the name of the SEMPQ, which the patcher can only open by a path in the system code page that fits
	const DWORD nMPQPath = GetModuleFileNameA(NULL, szMPQPath, MAX_PATH + 1);
	WCHAR szWidePath[MAX_PATH + 2];
	const DWORD nWidePath = GetModuleFileNameW(NULL, szWidePath, MAX_PATH + 2);
	BOOL bUsedDefault = FALSE;
	char szCheck[MAX_PATH + 1];
	if (!nMPQPath || nMPQPath > MAX_PATH || !nWidePath || nWidePath > MAX_PATH
		|| !WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, szWidePath, -1, szCheck, sizeof(szCheck), NULL, &bUsedDefault) || bUsedDefault)
	{
		ShowMessage("Unable to perform the patch. This SEMPQ's path is too long, or has letters that this version of Windows can't use in it. Move or rename it, and try again.",
			settings.name.c_str(), MB_ICONSTOP);
		return 1;
	}


	// Find the patch target and its paths
	if (!LocatePatchTarget(settings, szSpawnPath, szTargetPath))
	{
		ShowMessage("Unable to locate the target to patch.", settings.name.c_str(), MB_ICONSTOP);

		return 1;
	}

	BOOL bCorrupted = TRUE, bPatched = FALSE;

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
				// Finally, do the patch. The program to start is started in its own folder, as when it's started on its own, and as MPQDraft starts it.
				GameLaunch launch;
				launch.patcherDLLPath = AnsiPath(szDLLPath);
				launch.programPath = AnsiPath(szSpawnPath);
				launch.parameters = settings.parameters;
				launch.targetPath = AnsiPath(szTargetPath);
				launch.flags = settings.flags;
				launch.shuntCount = settings.shuntCount;
				// The SEMPQ itself is the MPQ, if it has one
				if (settings.hasMPQ)
					launch.mpqs.push_back(AnsiPath(szMPQPath));
				launch.modules.assign(pAuxModules, pAuxModules + nModules);

				// Why the patch failed, if it did, is among what was reported. A plugin only reports before the game starts if it stops it.
				// The launcher lets go of the patcher DLL before the unpacked files are deleted.
				{
					GameLauncher launcher(launch);
					if (launcher.start())
						launcher.wait();
					ShowPatchProblem(launcher, settings.name.c_str());
					bPatched = launcher.succeeded();
				}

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
		ShowMessage("Unable to perform the patch. This SEMPQ is corrupted.", settings.name.c_str(), MB_ICONEXCLAMATION);
		return 1;
	}

	// So that whatever started the SEMPQ, such as a script, can tell
	return bPatched ? 0 : 1;
}
