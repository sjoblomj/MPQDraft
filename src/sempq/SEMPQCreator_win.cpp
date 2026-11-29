/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// SEMPQCreator.cpp - SEMPQ creation implementation

#include "sempq/SEMPQCreator.h"
#include "core/MPQDraftPlugin.h"

#ifdef _WIN32
#include "sempq/SEMPQData.h"
#include "core/PatcherFlags.h"
#include "core/PatchLimits.h"
#include "core/LaunchPaths.h"
#include "core/ModuleNames.h"
#include "sempq/IconFile.h"
#include "common/QResource.h"
#include "common/ScopedHandle.h"
#include <windows.h>
#include <stdio.h>
#include <shlwapi.h>
#include <memory>
#include <new>
#include <utility>
#include "core/TextEncoding.h"

// A path in the system code page, in UTF-8, for a message
static std::string utf8Path(const std::string& path)
{
	return ansiToUtf8(path);
}

std::string cutSEMPQName(const std::string& name, unsigned int codePage)
{
	const size_t maxBytes = sizeof(((STUBDATA*)0)->szCustomName) - 1;
	const UINT cp = codePage ? codePage : GetACP();

	// Step a whole character at a time, and stop before one that doesn't fit
	size_t end = 0;
	while (end < name.size())
	{
		const unsigned char c = (unsigned char)name[end];
		size_t charSize = 1;
		if (cp == CP_UTF8)
			charSize = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
		else if (IsDBCSLeadByteEx(cp, c))
			charSize = 2;

		if (end + charSize > maxBytes)
			break;
		end += charSize;
	}

	return name.substr(0, end);
}

/////////////////////////////////////////////////////////////////////////////
// Forward declarations
/////////////////////////////////////////////////////////////////////////////

static std::unique_ptr<BYTE[]> CreateStubDataFromParams(const SEMPQCreationParams& params, CoreMessage& errorMessage);

/////////////////////////////////////////////////////////////////////////////
// The file the SEMPQ is saved as
/////////////////////////////////////////////////////////////////////////////

// The path in full, with backslashes, or as it is if Windows can't say
static std::string FullPath(const std::string& path)
{
	char szFullPath[MAX_PATH + 1];
	const DWORD nLength = GetFullPathNameA(path.c_str(), sizeof(szFullPath), szFullPath, NULL);
	return nLength && nLength < sizeof(szFullPath) ? std::string(szFullPath) : path;
}

// Whether the two paths are the same file, however they're written, and also if they're two names of one file, as hard links are
static bool IsSameFile(const std::string& first, const std::string& second)
{
	if (first.empty() || second.empty())
		return false;

	// Opened without asking to read or write, so that a file in use can be looked at too
	const DWORD dwShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
	const ScopedHandle hFirst(CreateFileA(first.c_str(), 0, dwShareAll, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL));
	const ScopedHandle hSecond(CreateFileA(second.c_str(), 0, dwShareAll, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL));

	bool bSame;
	BY_HANDLE_FILE_INFORMATION firstInfo, secondInfo;
	if (hFirst.valid() && hSecond.valid()
		&& GetFileInformationByHandle(hFirst.get(), &firstInfo) && GetFileInformationByHandle(hSecond.get(), &secondInfo))
	{
		bSame = firstInfo.dwVolumeSerialNumber == secondInfo.dwVolumeSerialNumber
			&& firstInfo.nFileIndexHigh == secondInfo.nFileIndexHigh
			&& firstInfo.nFileIndexLow == secondInfo.nFileIndexLow;
	}
	else
		// One of them doesn't exist, or can't be looked at, which leaves the names
		bSame = lstrcmpiA(FullPath(first).c_str(), FullPath(second).c_str()) == 0;

	return bSame;
}

// If the SEMPQ would be saved over one of the files it's made from, or the program it starts, says which. That file would be emptied before it's read.
static bool IsOutputAnInput(const SEMPQCreationParams& params, CoreMessage& errorMessage)
{
	// A relative path to the program is taken from the SEMPQ's folder, as the SEMPQ takes it
	const std::string target = params.target.programPath.empty() ? std::string() : pathFromFolder(params.target.programPath, parentDirectory(FullPath(params.outputPath)));
	std::vector<std::pair<CoreMessageCode, std::string>> inputs = {
		{CoreMessageCode::SEMPQOverItsMPQ, params.mpqPath}, {CoreMessageCode::SEMPQOverItsIcon, params.iconPath}, {CoreMessageCode::SEMPQOverItsProgram, target}};
	for (const MPQDRAFTPLUGINMODULE& module : params.pluginModules)
		inputs.push_back({CoreMessageCode::SEMPQOverAPluginFile, module.szModuleFileName});

	for (const auto& input : inputs)
	{
		if (IsSameFile(params.outputPath, input.second))
		{
			errorMessage = CoreMessage(input.first, {utf8Path(input.second)});
			return true;
		}
	}
	return false;
}

// The SEMPQ is written under another name in the folder it's saved to, and only takes its own name once it's complete. One that fails or is cancelled then leaves nothing behind, and the file that had the name is still there.
class UnfinishedSEMPQ
{
public:
	~UnfinishedSEMPQ()
	{
		if (!path.empty())
			DeleteFileA(path.c_str());
	}

	// Creates the file, empty, beside where the SEMPQ will be. Its name is '~' and hexadecimal
	// digits, no longer than the SEMPQ's, so that its path is short enough wherever the SEMPQ's
	// is. GetTempFileName needs 14 characters to spare in the folder's path.
	bool create(const std::string& outputPath)
	{
		const std::string fullPath = FullPath(outputPath);
		const std::string folder = parentDirectory(fullPath);
		const std::string prefix = folder.empty() || folder.back() == '\\' ? folder : folder + "\\";
		if (folder.empty() || fullPath.length() <= prefix.length())
			return false;
		const size_t nameLength = fullPath.length() - prefix.length();
		const int nDigits = (int)(nameLength < 5 ? nameLength - 1 : 4);
		if (nDigits < 1)
			return false;

		const DWORD nNames = 1u << (4 * nDigits);
		const DWORD dwStart = GetTickCount() ^ GetCurrentProcessId();
		for (DWORD i = 0; i < nNames; i++)
		{
			char szName[8];
			snprintf(szName, sizeof(szName), "~%0*lX", nDigits, (unsigned long)((dwStart + i) % nNames));
			const std::string candidate = prefix + szName;
			HANDLE hFile = CreateFileA(candidate.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
			if (hFile != INVALID_HANDLE_VALUE)
			{
				CloseHandle(hFile);
				path = candidate;
				return true;
			}
			// Only a name that's taken is worth trying again with another
			const DWORD dwError = GetLastError();
			if (dwError != ERROR_FILE_EXISTS && dwError != ERROR_ALREADY_EXISTS && dwError != ERROR_ACCESS_DENIED)
				return false;
		}
		return false;
	}

	// Gives it the SEMPQ's name, in place of any file that has it
	bool finish(const std::string& outputPath)
	{
		if (!MoveFileExA(path.c_str(), outputPath.c_str(), MOVEFILE_REPLACE_EXISTING))
			return false;

		path.clear();
		return true;
	}

	std::string path;
};

bool isSEMPQFile(const std::string& path)
{
	// Loaded for its resources only, so nothing in it is run. As an image, only the program at the start of the file is mapped, and not the MPQ after it, however large that is.
	HMODULE hFile = LoadLibraryExA(path.c_str(), NULL, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
	if (!hFile)
		return false;

	HRSRC hStubData = FindResourceA(hFile, "STUBDATA", "BIN");
	const bool bSEMPQ = hStubData && SizeofResource(hFile, hStubData) >= STUBDATASIZE;

	FreeLibrary(hFile);
	return bSEMPQ;
}

// Whether the file is missing, or there and can be written to. A SEMPQ that's running can't be, nor a read-only file.
static bool CanBeReplaced(const std::string& path)
{
	if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES)
		return true;

	HANDLE hFile = CreateFileA(path.c_str(), GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE)
		return false;

	CloseHandle(hFile);
	return true;
}

SEMPQBinaries sempqBinariesFromFiles(const std::string& stubPath, const std::string& patcherDLLPath)
{
	SEMPQBinaries binaries;
	binaries.writeStub = [stubPath](const std::string& path) { return CopyFileA(stubPath.c_str(), path.c_str(), FALSE) != FALSE; };
	binaries.writePatcherDLL = [patcherDLLPath](const std::string& path) { return CopyFileA(patcherDLLPath.c_str(), path.c_str(), FALSE) != FALSE; };
	return binaries;
}

/////////////////////////////////////////////////////////////////////////////
// SEMPQCreator implementation
/////////////////////////////////////////////////////////////////////////////

bool SEMPQCreator::createSEMPQ(
	const SEMPQCreationParams& params,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
	// Validate parameters
	if (params.outputPath.empty())
	{
		errorMessage = CoreMessage(CoreMessageCode::OutputPathEmpty);
		return false;
	}

	if (params.sempqName.empty())
	{
		errorMessage = CoreMessage(CoreMessageCode::SEMPQNameEmpty);
		return false;
	}

	for (const std::string* path : {&params.outputPath, &params.mpqPath, &params.iconPath, &params.target.programPath})
	{
		if (!isPathShortEnough(*path))
		{
			errorMessage = CoreMessage(CoreMessageCode::PathTooLong, {utf8Path(*path)});
			return false;
		}
	}

	// Check the icon now, so that a bad one doesn't leave a partly written SEMPQ behind
	// Its text is in English only, as IconFile's
	std::string iconError;
	if (!params.iconPath.empty() && !validateIconFile(params.iconPath, iconError))
	{
		errorMessage = CoreMessage::plain(iconError);
		return false;
	}

	// MPQ is optional - but if specified, it must exist
	bool hasMPQ = !params.mpqPath.empty();

	const char* limitError = checkPatchLimits(hasMPQ ? 1 : 0, (DWORD)params.pluginModules.size(), params.pluginModules.data());
	if (!limitError)
		limitError = checkPatchFlags(params.target.flags, params.target.shuntCount);
	if (limitError)
	{
		errorMessage = CoreMessage::plain(limitError);
		return false;
	}

	// The stub unpacks each file by its plugin's number and its own, so of two with the same numbers, the second would get the first one's contents
	for (size_t iModule = 0; iModule < params.pluginModules.size(); iModule++)
	{
		const MPQDRAFTPLUGINMODULE& module = params.pluginModules[iModule];
		for (size_t iEarlier = 0; iEarlier < iModule; iEarlier++)
		{
			const MPQDRAFTPLUGINMODULE& earlier = params.pluginModules[iEarlier];
			// The same file twice is no harm
			if (earlier.dwComponentID == module.dwComponentID && earlier.dwModuleID == module.dwModuleID
				&& _stricmp(earlier.szModuleFileName, module.szModuleFileName) != 0)
			{
				char szPlugin[16];
				sprintf(szPlugin, "0x%08lX", (unsigned long)module.dwComponentID);
				errorMessage = CoreMessage(CoreMessageCode::PluginFilesSameNumbers, {szPlugin, std::to_string((unsigned long)module.dwModuleID),
					utf8Path(earlier.szModuleFileName), utf8Path(module.szModuleFileName)});
				return false;
			}
		}
	}

	if (hasMPQ)
	{
		// Check if MPQ file exists
		DWORD dwAttrib = GetFileAttributesA(params.mpqPath.c_str());
		if (dwAttrib == INVALID_FILE_ATTRIBUTES || (dwAttrib & FILE_ATTRIBUTE_DIRECTORY))
		{
			errorMessage = CoreMessage(CoreMessageCode::MPQMissing, {utf8Path(params.mpqPath)});
			return false;
		}
	}

	if (IsOutputAnInput(params, errorMessage))
		return false;

	// A SEMPQ is a program, and Windows only runs it as one if its name says so
	if (!hasExeExtension(params.outputPath))
	{
		errorMessage = CoreMessage(CoreMessageCode::OutputNotExe, {utf8Path(params.outputPath)});
		return false;
	}

	// Found out now, rather than once everything has been written
	if (!CanBeReplaced(params.outputPath))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantReplaceFile, {utf8Path(params.outputPath)});
		return false;
	}

	UnfinishedSEMPQ unfinished;
	if (!unfinished.create(params.outputPath))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantCreateFile, {utf8Path(params.outputPath)});
		return false;
	}

	// Step 1: Write stub to SEMPQ
	if (!writeStubToSEMPQ(params, unfinished.path, progressCallback, errorMessage))
		return false;

	// Step 1.5: Write custom icon to SEMPQ (if specified)
	if (!params.iconPath.empty())
	{
		if (!writeIconToSEMPQ(params, unfinished.path, progressCallback, cancellationCheck, errorMessage))
			return false;
	}

	// Step 2: Write plugins to SEMPQ
	if (!writePluginsToSEMPQ(params, unfinished.path, progressCallback, cancellationCheck, errorMessage))
		return false;

	// Step 3: Write MPQ to SEMPQ (only if an MPQ was specified)
	if (hasMPQ)
	{
		if (!writeMPQToSEMPQ(params, unfinished.path, progressCallback, cancellationCheck, errorMessage))
			return false;
	}
	else
	{
		// Skip MPQ writing, report progress as if it completed
		if (progressCallback)
			progressCallback(WRITE_MPQ_INITIAL_PROGRESS, "No MPQ specified, skipping MPQ embedding...\n");
	}

	if (!unfinished.finish(params.outputPath))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantReplaceFile, {utf8Path(params.outputPath)});
		return false;
	}

	// Success!
	if (progressCallback)
		progressCallback(WRITE_FINISHED, "SEMPQ created successfully!");
	return true;
}

// Helper: Get the offset where stub data should be written in the stub executable
static DWORD GetStubDataWriteOffset(const std::string& stubFileName)
{
	// Manually finding the address of the stub data in an executable is to
	// be avoided, where possible. Fortunately, there's a clever way to get
	// this information through Windows: the LOAD_LIBRARY_AS_DATAFILE flag.
	// When this flag is used to load a module, the file is mapped into
	// memory as a single chunk, in exactly the same format as the file
	// itself. Some Windows functions (including the resource functions) are
	// able to operate on a file loaded in this way. In this case, the RVA of
	// the resource corresponds exactly to the file offset.
	if (stubFileName.empty())
		return 0;

	// Load the stub as a data file
	HMODULE hStub = LoadLibraryExA(stubFileName.c_str(), NULL, LOAD_LIBRARY_AS_DATAFILE);
	if (!hStub)
		return 0;

	DWORD dwRetVal = 0;

	// The three steps to getting a resource pointer: find, load, and lock
	HRSRC hStubData = FindResourceA(hStub, "STUBDATA", "BIN");
	if (hStubData)
	{
		HGLOBAL hStubDataGlobal = LoadResource(hStub, hStubData);
		if (hStubDataGlobal)
		{
			LPVOID lpvStubData = LockResource(hStubDataGlobal);
			DWORD dwStubDataSize = SizeofResource(hStub, hStubData);

			if (lpvStubData && dwStubDataSize >= STUBDATASIZE)
				// Got it
				// Note that in Windows modules always begin at 64 KB offsets,
				// which leaves these 16 bits in the HMODULE free for Windows
				// to use for flags (though I only know of one bit that is
				// used in that way); consequently, we must filter out these
				// flags before we subtract.
				dwRetVal = (DWORD)((UINT_PTR)lpvStubData
					- ((UINT_PTR)hStub & ~(UINT_PTR)0xFFFF));
		}
	}

	FreeLibrary(hStub);

	return dwRetVal;
}

bool SEMPQCreator::writeStubToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string& filePath,
	ProgressCallback progressCallback,
	CoreMessage& errorMessage)
{
	if (progressCallback)
		progressCallback(WRITE_STUB_INITIAL_PROGRESS, "Writing Executable Code...\n");

	// Create the STUBDATA from parameters
	const std::unique_ptr<BYTE[]> stubData = CreateStubDataFromParams(params, errorMessage);
	if (!stubData)
		return false;
	const STUBDATA* pStubData = (const STUBDATA*)stubData.get();

	// We've got a couple tasks to do here. First, we need to create the SEMPQ
	// file and write the unmodified version of the stub.
	if (!binaries.writeStub || !binaries.writeStub(filePath))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantCreateFile, {utf8Path(params.outputPath)});
		return false;
	}

	// Next, create the new stub data that contains the info for our mod
	DWORD dwStubDataOffset = GetStubDataWriteOffset(filePath);
	if (!dwStubDataOffset)
	{
		errorMessage = CoreMessage(CoreMessageCode::InternalError, {"unable to locate stub data offset"});
		return false;
	}

	// Open the file, and...
	const ScopedHandle hSEMPQ(CreateFileA(filePath.c_str(),
		GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL));
	if (!hSEMPQ.valid())
	{
		errorMessage = CoreMessage(CoreMessageCode::CantOpenFile, {utf8Path(params.outputPath)});
		return false;
	}

	// Write the stub data
	bool bRetVal = false;
	DWORD dwBytesWritten;
	if (SetFilePointer(hSEMPQ.get(), dwStubDataOffset, NULL, FILE_BEGIN) == dwStubDataOffset
		&& WriteFile(hSEMPQ.get(), pStubData, pStubData->cbSize, &dwBytesWritten, NULL)
		&& (dwBytesWritten == pStubData->cbSize))
		bRetVal = true;	// Success
	else
	{
		errorMessage = CoreMessage(CoreMessageCode::CantWriteFile, {utf8Path(params.outputPath)});
	}

	return bRetVal;
}

bool SEMPQCreator::writePluginsToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string& filePath,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
	if (progressCallback)
		progressCallback(WRITE_PLUGINS_INITIAL_PROGRESS, "Writing Plugins...\n");

	// First, extract the MPQDraft patcher DLL to a temporary file.
	// This DLL is REQUIRED for the SEMPQ to function - the stub executable
	// loads it to perform the actual patching.
	char szTempFolder[MAX_PATH + 1], szPatcherDLLPath[MAX_PATH + 1];
	const DWORD nTempFolder = GetTempPathA(sizeof(szTempFolder), szTempFolder);
	if (!nTempFolder || nTempFolder >= sizeof(szTempFolder) || !GetTempFileNameA(szTempFolder, "MPQ", 0, szPatcherDLLPath))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantExtractPatcher);
		return false;
	}
	if (!binaries.writePatcherDLL || !binaries.writePatcherDLL(szPatcherDLLPath))
	{
		DeleteFileA(szPatcherDLLPath);
		errorMessage = CoreMessage(CoreMessageCode::CantExtractPatcher);
		return false;
	}

	// Open the EFS file for writing. We always need to create the EFS file
	// because the patcher DLL must be embedded even if there are no user plugins.
	EFSHANDLEFORWRITE hEFSFile = OpenEFSFileForWrite(filePath.c_str(), 0);
	if (!hEFSFile)
	{
		DeleteFileA(szPatcherDLLPath);
		errorMessage = CoreMessage(CoreMessageCode::CantOpenEFS);
		return false;
	}

	bool bRetVal = false, bCancel = false;

	// First, add the MPQDraft patcher DLL with the required component/module IDs.
	// The stub executable looks for this specific DLL by these IDs.
	// Note: bExecute (dwData) must be FALSE - the patcher DLL is not a plugin,
	// it's loaded directly by the stub to perform patching.
	const BOOL bAddedDLL = AddToEFSFile(hEFSFile, szPatcherDLLPath,
		MPQDRAFT_COMPONENT,
		MPQDRAFTDLL_MODULE,
		FALSE, 0);  // bExecute=FALSE - not a plugin
	// It's in the SEMPQ now, so the copy isn't left in the temporary folder until MPQDraft exits
	DeleteFileA(szPatcherDLLPath);
	if (!bAddedDLL)
	{
		errorMessage = CoreMessage(CoreMessageCode::CantWritePatcher);
		CloseEFSFileForWrite(hEFSFile);
		return false;
	}

	// Now add any user-specified plugin modules
	size_t iCurModule;
	for (iCurModule = 0; iCurModule < params.pluginModules.size(); iCurModule++)
	{
		const MPQDRAFTPLUGINMODULE& module = params.pluginModules[iCurModule];

		// Use the actual component/module IDs from the plugin module structure
		if (!AddToEFSFile(hEFSFile, module.szModuleFileName,
			module.dwComponentID,
			module.dwModuleID,
			module.bExecute, 0))
			break;

		// Update the progress bar
		int progress = (int)(((float)iCurModule
			* (float)WRITE_PLUGINS_PROGRESS_SIZE / (float)params.pluginModules.size())
			+ (float)WRITE_PLUGINS_INITIAL_PROGRESS);
		if (progressCallback)
			progressCallback(progress, "Writing Plugins...\n");

		// Check for cancellation
		if (cancellationCheck && cancellationCheck())
		{
			bCancel = true;
			break;	// Abort
		}
	}

	// The modules' file names, so that the stub can unpack them under those
	bool bNamesWritten = false;
	if (iCurModule == params.pluginModules.size())
	{
		std::vector<NamedModule> named;
		for (const MPQDRAFTPLUGINMODULE& module : params.pluginModules)
		{
			NamedModule entry;
			entry.key = ModuleKey(module.dwComponentID, module.dwModuleID);
			entry.path = module.szModuleFileName;
			named.push_back(entry);
		}
		const std::string text = FormatModuleNames(named);

		char szTempDir[MAX_PATH], szNamesPath[MAX_PATH];
		if (GetTempPathA(sizeof(szTempDir), szTempDir) && GetTempFileNameA(szTempDir, "MQD", 0, szNamesPath))
		{
			HANDLE hNames = CreateFileA(szNamesPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
			DWORD nWritten = 0;
			if (hNames != INVALID_HANDLE_VALUE)
			{
				bNamesWritten = WriteFile(hNames, text.data(), (DWORD)text.size(), &nWritten, NULL) && nWritten == text.size();
				CloseHandle(hNames);
			}
			bNamesWritten = bNamesWritten && AddToEFSFile(hEFSFile, szNamesPath, MPQDRAFT_COMPONENT, MPQDRAFT_NAMES_MODULE, FALSE, 0);
			DeleteFileA(szNamesPath);
		}
	}

	// Success is whether we were able to write all modules
	if (iCurModule == params.pluginModules.size() && bNamesWritten) {
		bRetVal = true;
	} else if (!bCancel) {
		errorMessage = CoreMessage(CoreMessageCode::CantWritePlugins, {utf8Path(params.outputPath)});
	} else {
		errorMessage = CoreMessage(CoreMessageCode::Cancelled);
	}

	// Closing writes the list of the files, without which the SEMPQ can't find them
	if (!CloseEFSFileForWrite(hEFSFile) && bRetVal)
	{
		errorMessage = CoreMessage(CoreMessageCode::CantWritePluginList, {utf8Path(params.outputPath)});
		bRetVal = false;
	}

	return bRetVal;
}

bool SEMPQCreator::writeMPQToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string& filePath,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
	if (progressCallback)
		progressCallback(WRITE_MPQ_INITIAL_PROGRESS, "Writing MPQ Data...\n");

	// Open the SEMPQ file for writing
	const ScopedHandle sempqFile(CreateFileA(filePath.c_str(),
		GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL));
	if (!sempqFile.valid())
	{
		errorMessage = CoreMessage(CoreMessageCode::CantOpenFile, {utf8Path(params.outputPath)});
		return false;
	}
	const HANDLE hSEMPQ = sempqFile.get();

	// Open the MPQ file for reading
	const ScopedHandle mpqFile(CreateFileA(params.mpqPath.c_str(), GENERIC_READ,
		FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL));
	if (!mpqFile.valid()) {
		errorMessage = CoreMessage(CoreMessageCode::CantOpenMPQ, {utf8Path(params.mpqPath)});
		return false;
	}
	const HANDLE hMPQ = mpqFile.get();

	// Get file sizes
	DWORD dwMPQOffset = GetFileSize(hSEMPQ, NULL),
		dwMPQSize = GetFileSize(hMPQ, NULL),
		dwRemaining = dwMPQSize, dwTransferred = 0;

	// Storm searches for MPQs in a file one sector (512 bytes) at a time, so
	// our archive must be written on a sector boundary. Under anything but
	// FUBAR conditions, this condition should automatically be met, as
	// executables must have sizes that are multiples of either 512 or 4096
	// bytes, and the EFS code is also smart enough to ensure this.
	if ((dwMPQOffset % 512) != 0)
	{
		errorMessage = CoreMessage(CoreMessageCode::InternalError, {"MPQ offset is not sector-aligned"});
		return false;
	}

    // 96 is the size of an empty MPQ with a 4-entry hash table (I can't
    // recall if the minimum hash table size is 4 or 16, off the top of my
    // head.
	if (dwMPQSize < 96)
	{
		errorMessage = CoreMessage(CoreMessageCode::MPQTooSmall, {utf8Path(params.mpqPath)});
		return false;
	}

	// Allocate the read buffer
	const DWORD dwMaxBufferSize = 256 * 1024;
	DWORD dwBufferSize = (dwRemaining < dwMaxBufferSize) ? dwRemaining : dwMaxBufferSize;

	std::unique_ptr<BYTE[]> readBuffer(new (std::nothrow) BYTE[dwBufferSize]);
	if (!readBuffer)
	{
		errorMessage = CoreMessage(CoreMessageCode::OutOfMemory, {std::to_string(dwBufferSize)});
		return false;
	}

	// This is a very simple pump in, pump out function: we read in a buffer
	// full from the MPQ, write it out to the SEMPQ.
	SetFilePointer(hSEMPQ, 0, NULL, FILE_END);
	SetFilePointer(hMPQ, 0, NULL, FILE_BEGIN);

	bool bRetVal = false, bCancel = false;
	// Only a new percentage is reported, as each report redraws the wizard's log
	int lastProgress = WRITE_MPQ_INITIAL_PROGRESS;
	while (dwRemaining)
	{
		DWORD dwBlockSize = (dwRemaining < dwBufferSize) ? dwRemaining : dwBufferSize;
		DWORD dwBytesRead;

		// In and out
		if (!ReadFile(hMPQ, readBuffer.get(), dwBlockSize, &dwBytesRead, NULL)
			|| (dwBytesRead < dwBlockSize)
			|| !WriteFile(hSEMPQ, readBuffer.get(), dwBlockSize, &dwBytesRead, NULL)
			|| (dwBytesRead < dwBlockSize))
			break;

		// Check for cancellation
		if (cancellationCheck && cancellationCheck())
		{
			bCancel = true;
			break;
		}

		dwTransferred += dwBlockSize;
		dwRemaining -= dwBlockSize;

		// Finally, update the progress bar
		int progress = (int)(((float)dwTransferred
			* WRITE_MPQ_PROGRESS_SIZE
			/ (float)dwMPQSize) + WRITE_MPQ_INITIAL_PROGRESS);
		if (progressCallback && progress != lastProgress)
			progressCallback(progress, "Writing MPQ Data...\n");
		lastProgress = progress;
	}

	// Did we finish, or was there an error?
	if (!dwRemaining) {
		SetEndOfFile(hSEMPQ);
		bRetVal = true;
	} else if (!bCancel) {
		errorMessage = CoreMessage(CoreMessageCode::CantWriteFile, {utf8Path(params.outputPath)});
	} else {
		errorMessage = CoreMessage(CoreMessageCode::Cancelled);
	}

	if (bRetVal && progressCallback && lastProgress != WRITE_FINISHED)
		progressCallback(WRITE_FINISHED, "Writing MPQ Data...\n");

	return bRetVal;
}

// Helper: Create STUBDATA structure from parameters
static std::unique_ptr<BYTE[]> CreateStubDataFromParams(const SEMPQCreationParams& params, CoreMessage& errorMessage)
{
	// Validate parameters
	if (params.sempqName.empty())
	{
		errorMessage = CoreMessage(CoreMessageCode::SEMPQNameEmpty);
		return nullptr;
	}

	// Determine if we're using registry (built-in game) or custom path
	bool bUseRegistry = params.target.useRegistry;
	bool bUseCustomPath = !params.target.programPath.empty();

	if (!bUseRegistry && !bUseCustomPath)
	{
		errorMessage = CoreMessage(CoreMessageCode::NoTarget);
		return nullptr;
	}

	if (bUseRegistry && bUseCustomPath)
	{
		errorMessage = CoreMessage(CoreMessageCode::BothTargets);
		return nullptr;
	}

    // Compute the size for the stub data. We need this for both verifying
    // that it will all fit, and so we can get all the offsets correct.
	DWORD cbRegKeyName = 0, cbRegValueName = 0,
			cbTargetPathName = 0, cbTargetFileName = 0,
			cbSpawnFileName = 0, cbArgs = params.target.parameters.length() + 1;
	std::string targetDirectory;
	std::string targetFileNameToUse;
	std::string patchFileNameToUse;

	// Are we using a supported app, or a custom one?
	if (bUseRegistry)
	{
		// A built-in one
		// The file names are added to the folder in the registry. When the registry has the program itself, there are none.
		if (!params.target.valueIsFullPath && (params.target.targetFileName.empty() || params.target.spawnFileName.empty()))
		{
			errorMessage = CoreMessage(CoreMessageCode::RegistryFileNamesMissing);
			return nullptr;
		}

		cbRegKeyName     = params.target.registryKey   .length() + 1;
		cbRegValueName   = params.target.registryValue .length() + 1;

		cbTargetFileName = params.target.targetFileName.length() + 1;
		cbSpawnFileName  = params.target.spawnFileName .length() + 1;
	}
	else
	{
		// Custom one
		// Create the target path
		targetDirectory = parentDirectory(params.target.programPath);
		const char* lpszFileName = PathFindFileNameA(params.target.programPath.c_str());

		if (!lpszFileName || !*lpszFileName)
		{
			errorMessage = CoreMessage(CoreMessageCode::TargetWithoutFileName);
			return nullptr;
		}

		targetFileNameToUse = lpszFileName;
		// The program to patch is the one started, unless that's a launcher, which starts the game beside it
		patchFileNameToUse = params.target.targetFileName.empty() ? targetFileNameToUse : params.target.targetFileName;
		cbTargetPathName = targetDirectory.length() + 1;
		cbSpawnFileName = targetFileNameToUse.length() + 1;
		cbTargetFileName = patchFileNameToUse.length() + 1;
	}

	// Compute the offsets of the strings
	DWORD nRegKeyOffset = sizeof(PATCHTARGETEX),
			nRegValueOffset   = nRegKeyOffset     + cbRegKeyName,
			nTargetPathOffset = nRegValueOffset   + cbRegValueName,
			nTargetFileOffset = nTargetPathOffset + cbTargetPathName,
			nSpawnFileOffset  = nTargetFileOffset + cbTargetFileName,
			nArgsOffset       = nSpawnFileOffset  + cbSpawnFileName,
			nStubSize = sizeof(STUBDATA) + nArgsOffset + cbArgs - nRegKeyOffset;

	// Long parameters, or a long target or registry entry, can take more room than the stub has.
	// In English, as MPQDraft's other limits.
	if (nStubSize > STUBDATASIZE)
	{
		errorMessage = CoreMessage::plain("The SEMPQ's parameters, target and registry entry are too long: together they take "
			+ std::to_string(nStubSize - sizeof(STUBDATA)) + " bytes, and a SEMPQ has room for " + std::to_string(SEMPQ_STRINGS_ROOM) + ".");
		return nullptr;
	}

	// Allocate space for all the data, cleared, as all of it is written to the SEMPQ, including the fields that aren't used
	std::unique_ptr<BYTE[]> stubData(new BYTE[nStubSize]());
	STUBDATA* pDataSEMPQ = (STUBDATA*)stubData.get();

	// Set up the basic stub data fields
	pDataSEMPQ->dwDummy = GetTickCount();
	pDataSEMPQ->cbSize = nStubSize;
	pDataSEMPQ->bHasMPQ = params.mpqPath.empty() ? FALSE : TRUE;
	pDataSEMPQ->patchTarget.grfFlags = params.target.flags;
	const std::string customName = cutSEMPQName(params.sempqName);
	strcpy(pDataSEMPQ->szCustomName, customName.c_str());

	// Set up the string pointers for the patch target
	PATCHTARGETEX& patchTarget = pDataSEMPQ->patchTarget;

	patchTarget.lpszRegistryKey    = (LPCSTR)nRegKeyOffset;
	patchTarget.lpszRegistryValue  = (LPCSTR)nRegValueOffset;

	patchTarget.lpszTargetPath     = (LPCSTR)nTargetPathOffset;
	patchTarget.lpszTargetFileName = (LPCSTR)nTargetFileOffset;
	patchTarget.lpszSpawnFileName  = (LPCSTR)nSpawnFileOffset;

	patchTarget.lpszArguments = (LPCSTR)nArgsOffset;

	// Actually create the patch target strings and other data
	if (bUseRegistry)
	{
		pDataSEMPQ->patchTarget.bUseRegistry = TRUE;

		strcpy((LPSTR)&pDataSEMPQ->patchTarget + nRegKeyOffset,     params.target.registryKey.c_str());
		strcpy((LPSTR)&pDataSEMPQ->patchTarget + nRegValueOffset,   params.target.registryValue.c_str());
		pDataSEMPQ->patchTarget.bValueIsFileName = params.target.valueIsFullPath ? TRUE : FALSE;

		strcpy((LPSTR)&pDataSEMPQ->patchTarget + nSpawnFileOffset,  params.target.spawnFileName.c_str());
		strcpy((LPSTR)&pDataSEMPQ->patchTarget + nTargetFileOffset, params.target.targetFileName.c_str());

		pDataSEMPQ->patchTarget.nShuntCount = params.target.shuntCount;
	}
	else
	{
		pDataSEMPQ->patchTarget.bUseRegistry = FALSE;

		strcpy((LPSTR)&pDataSEMPQ->patchTarget + nTargetPathOffset, targetDirectory.c_str());

		strcpy((LPSTR)&pDataSEMPQ->patchTarget + nTargetFileOffset, patchFileNameToUse.c_str());
		strcpy((LPSTR)&pDataSEMPQ->patchTarget + nSpawnFileOffset,  targetFileNameToUse.c_str());

		pDataSEMPQ->patchTarget.nShuntCount = params.target.shuntCount;
	}

	strcpy((LPSTR)&pDataSEMPQ->patchTarget + nArgsOffset, params.target.parameters.c_str());

	return stubData;
}

/////////////////////////////////////////////////////////////////////////////
// Icon resource structures (the .ico file structures are in IconFile.h)
/////////////////////////////////////////////////////////////////////////////

#pragma pack(push, 1)

// Icon directory entry in RT_GROUP_ICON resource
typedef struct {
	BYTE  bWidth;
	BYTE  bHeight;
	BYTE  bColorCount;
	BYTE  bReserved;
	WORD  wPlanes;
	WORD  wBitCount;
	DWORD dwBytesInRes;
	WORD  nId;             // Resource ID of the icon
} GRPICONDIRENTRY;

// Group icon directory header (for RT_GROUP_ICON resource)
typedef struct {
	WORD idReserved;
	WORD idType;
	WORD idCount;
	// GRPICONDIRENTRY entries follow
} GRPICONDIR;

#pragma pack(pop)

// The stub's own icon, IDI_MAINICON in stub/resource.h
static const WORD STUB_ICON_ID = 105;

// A resource of a program, in one language
struct ExistingResource
{
	LPCSTR lpszType;
	bool bNamedByNumber;
	WORD wID;
	std::string name;
	WORD wLanguage;
};

static BOOL CALLBACK AddExistingResource(HMODULE, LPCSTR lpszType, LPCSTR lpszName, WORD wLanguage, LONG_PTR lParam)
{
	ExistingResource resource;
	resource.lpszType = lpszType;
	resource.bNamedByNumber = IS_INTRESOURCE(lpszName);
	resource.wID = resource.bNamedByNumber ? (WORD)(UINT_PTR)lpszName : 0;
	if (!resource.bNamedByNumber)
		resource.name = lpszName;
	resource.wLanguage = wLanguage;
	((std::vector<ExistingResource>*)lParam)->push_back(resource);
	return TRUE;
}

static BOOL CALLBACK AddExistingResourcesByName(HMODULE hModule, LPCSTR lpszType, LPSTR lpszName, LONG_PTR lParam)
{
	EnumResourceLanguagesA(hModule, lpszType, lpszName, AddExistingResource, lParam);
	return TRUE;
}

// The icons a program has, and their images, in every language
static bool FindIconResources(const std::string& filePath, std::vector<ExistingResource>& resources)
{
	HMODULE hProgram = LoadLibraryExA(filePath.c_str(), NULL, LOAD_LIBRARY_AS_DATAFILE);
	if (!hProgram)
		return false;

	EnumResourceNamesA(hProgram, MAKEINTRESOURCEA(14) /* RT_GROUP_ICON */, AddExistingResourcesByName, (LONG_PTR)&resources);
	EnumResourceNamesA(hProgram, MAKEINTRESOURCEA(3) /* RT_ICON */, AddExistingResourcesByName, (LONG_PTR)&resources);

	// The file has to be let go of before its resources can be changed
	FreeLibrary(hProgram);
	return true;
}

bool SEMPQCreator::writeIconToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string& filePath,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
	if (cancellationCheck && cancellationCheck())
	{
		errorMessage = CoreMessage(CoreMessageCode::Cancelled);
		return false;
	}

	if (progressCallback)
		progressCallback(WRITE_STUB_INITIAL_PROGRESS + 2, "Writing Custom Icon...\n");

	// Check if icon file exists
	DWORD dwAttrib = GetFileAttributesA(params.iconPath.c_str());
	if (dwAttrib == INVALID_FILE_ATTRIBUTES || (dwAttrib & FILE_ATTRIBUTE_DIRECTORY))
	{
		errorMessage = CoreMessage(CoreMessageCode::IconMissing, {utf8Path(params.iconPath)});
		return false;
	}

	// Open and read the icon file
	const ScopedHandle iconFile(CreateFileA(params.iconPath.c_str(), GENERIC_READ,
		FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL));
	const HANDLE hIconFile = iconFile.get();
	if (!iconFile.valid())
	{
		errorMessage = CoreMessage(CoreMessageCode::CantOpenIcon, {utf8Path(params.iconPath)});
		return false;
	}

	DWORD dwIconFileSize = GetFileSize(hIconFile, NULL);

	// Read the entire icon file into memory
	std::vector<BYTE> iconData(dwIconFileSize);
	LPBYTE lpIconData = iconData.data();
	DWORD dwBytesRead;
	if (!ReadFile(hIconFile, lpIconData, dwIconFileSize, &dwBytesRead, NULL) ||
		dwBytesRead != dwIconFileSize)
	{
		errorMessage = CoreMessage(CoreMessageCode::CantReadIcon, {utf8Path(params.iconPath)});
		return false;
	}

	// Parse the icon file header. createSEMPQ has checked the file, but it could have changed since.
	std::string iconError;
	if (!validateIconData(lpIconData, dwIconFileSize, iconError))
	{
		errorMessage = CoreMessage(CoreMessageCode::InvalidIcon, {utf8Path(params.iconPath), iconError});
		return false;
	}

	ICONDIR* pIconDir = (ICONDIR*)lpIconData;
	WORD nIconCount = pIconDir->idCount;
	ICONDIRENTRY* pIconEntries = (ICONDIRENTRY*)(lpIconData + sizeof(ICONDIR));

	// The stub's own icon and its images are replaced. Windows shows the first icon a program has, and picks an image by its number and then by language, so if the stub's were left in, which of the two icons is shown would depend on their numbers, and on the language Windows is in where their images have the same number.
	std::vector<ExistingResource> stubIcons;
	if (!FindIconResources(filePath, stubIcons))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantReadResources, {utf8Path(params.outputPath)});
		return false;
	}

	// Begin updating resources in the SEMPQ file
	HANDLE hUpdate = BeginUpdateResourceA(filePath.c_str(), FALSE);
	if (hUpdate == NULL)
	{
		errorMessage = CoreMessage(CoreMessageCode::CantBeginResourceUpdate, {utf8Path(params.outputPath)});
		return false;
	}

	bool bSuccess = true;

	// The new icon gets the number and the language of the stub's own, and its images are numbered from 1 in that language, as the stub's are, so that they're written over the stub's
	WORD wIconID = STUB_ICON_ID, wIconLanguage = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);
	for (const ExistingResource& resource : stubIcons)
	{
		if (resource.lpszType == MAKEINTRESOURCEA(14) /* RT_GROUP_ICON */ && resource.bNamedByNumber)
		{
			wIconID = resource.wID;
			wIconLanguage = resource.wLanguage;
			break;
		}
	}

	// Whatever else the stub has of icons and images is removed. Wine removes nothing here, though it says it has, which is why they're written over where they can be.
	for (const ExistingResource& resource : stubIcons)
	{
		const bool bSameLanguage = resource.bNamedByNumber && resource.wLanguage == wIconLanguage;
		if (bSameLanguage && resource.lpszType == MAKEINTRESOURCEA(14) /* RT_GROUP_ICON */ && resource.wID == wIconID)
			continue;
		if (bSameLanguage && resource.lpszType == MAKEINTRESOURCEA(3) /* RT_ICON */ && resource.wID >= 1 && resource.wID <= nIconCount)
			continue;

		LPCSTR lpszName = resource.bNamedByNumber ? MAKEINTRESOURCEA(resource.wID) : resource.name.c_str();
		if (!UpdateResourceA(hUpdate, resource.lpszType, lpszName, resource.wLanguage, NULL, 0))
		{
			bSuccess = false;
			errorMessage = CoreMessage(CoreMessageCode::CantRemoveStubIcon);
			break;
		}
	}

	// Create the GRPICONDIR structure for RT_GROUP_ICON
	// Size = header + entries
	DWORD dwGrpIconSize = sizeof(GRPICONDIR) + nIconCount * sizeof(GRPICONDIRENTRY);
	std::vector<BYTE> grpIconData(dwGrpIconSize);
	LPBYTE lpGrpIconData = grpIconData.data();
	GRPICONDIR* pGrpIconDir = (GRPICONDIR*)lpGrpIconData;
	pGrpIconDir->idReserved = 0;
	pGrpIconDir->idType = 1;
	pGrpIconDir->idCount = nIconCount;

	GRPICONDIRENTRY* pGrpEntries = (GRPICONDIRENTRY*)(lpGrpIconData + sizeof(GRPICONDIR));

	// Add each icon image as a separate RT_ICON resource
	// Use resource IDs starting from 1
	for (WORD i = 0; i < nIconCount && bSuccess; i++)
	{
		ICONDIRENTRY* pEntry = &pIconEntries[i];
		WORD nIconId = i + 1;  // Resource IDs start at 1

		// Copy the icon image data
		LPBYTE lpImageData = lpIconData + pEntry->dwImageOffset;
		DWORD dwImageSize = pEntry->dwBytesInRes;

		// Update the RT_ICON resource
		if (!UpdateResourceA(hUpdate, MAKEINTRESOURCEA(3) /* RT_ICON */, MAKEINTRESOURCEA(nIconId),
			wIconLanguage,
			lpImageData, dwImageSize))
		{
			bSuccess = false;
			errorMessage = CoreMessage(CoreMessageCode::CantUpdateIcon, {std::to_string(nIconId)});
		}

		// Fill in the GRPICONDIRENTRY
		pGrpEntries[i].bWidth = pEntry->bWidth;
		pGrpEntries[i].bHeight = pEntry->bHeight;
		pGrpEntries[i].bColorCount = pEntry->bColorCount;
		pGrpEntries[i].bReserved = pEntry->bReserved;
		pGrpEntries[i].wPlanes = pEntry->wPlanes;
		pGrpEntries[i].wBitCount = pEntry->wBitCount;
		pGrpEntries[i].dwBytesInRes = pEntry->dwBytesInRes;
		pGrpEntries[i].nId = nIconId;
	}

	// Add the icon itself, which lists the images, in place of the stub's own
	if (bSuccess)
	{
		if (!UpdateResourceA(hUpdate, MAKEINTRESOURCEA(14) /* RT_GROUP_ICON */, MAKEINTRESOURCEA(wIconID),
			wIconLanguage,
			lpGrpIconData, dwGrpIconSize))
		{
			bSuccess = false;
			errorMessage = CoreMessage(CoreMessageCode::CantUpdateGroupIcon);
		}
	}

	if (!EndUpdateResourceA(hUpdate, !bSuccess))
	{
		if (bSuccess)
		{
			errorMessage = CoreMessage(CoreMessageCode::CantCommitResources, {utf8Path(params.outputPath)});
			bSuccess = false;
		}
	}

	return bSuccess;
}

#else

// non-Windows stub implementation
// SEMPQ creation is Windows-only functionality

std::string cutSEMPQName(const std::string& name, unsigned int codePage)
{
	(void)codePage;
	return name.substr(0, 31);
}

bool isSEMPQFile(const std::string&)
{
	return false;
}

bool SEMPQCreator::createSEMPQ(
	const SEMPQCreationParams& params,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
    (void)params;            // Suppress unused parameter warning
    (void)progressCallback;  // Suppress unused parameter warning
    (void)cancellationCheck; // Suppress unused parameter warning
	errorMessage = CoreMessage(CoreMessageCode::SEMPQOnlyOnWindows);
	return false;
}

bool SEMPQCreator::writeStubToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string&,
	ProgressCallback progressCallback,
	CoreMessage& errorMessage)
{
    (void)params;            // Suppress unused parameter warning
    (void)progressCallback;  // Suppress unused parameter warning
	errorMessage = CoreMessage(CoreMessageCode::SEMPQOnlyOnWindows);
	return false;
}

bool SEMPQCreator::writePluginsToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string&,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
    (void)params;            // Suppress unused parameter warning
    (void)progressCallback;  // Suppress unused parameter warning
    (void)cancellationCheck; // Suppress unused parameter warning
	errorMessage = CoreMessage(CoreMessageCode::SEMPQOnlyOnWindows);
	return false;
}

bool SEMPQCreator::writeMPQToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string&,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
    (void)params;            // Suppress unused parameter warning
    (void)progressCallback;  // Suppress unused parameter warning
    (void)cancellationCheck; // Suppress unused parameter warning
	errorMessage = CoreMessage(CoreMessageCode::SEMPQOnlyOnWindows);
	return false;
}

bool SEMPQCreator::writeIconToSEMPQ(
	const SEMPQCreationParams& params,
	const std::string&,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
    (void)params;            // Suppress unused parameter warning
    (void)progressCallback;  // Suppress unused parameter warning
    (void)cancellationCheck; // Suppress unused parameter warning
	errorMessage = CoreMessage(CoreMessageCode::SEMPQOnlyOnWindows);
	return false;
}

SEMPQBinaries sempqBinariesFromFiles(const std::string&, const std::string&)
{
	return SEMPQBinaries();
}

#endif // _WIN32
