/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// SEMPQCreator_win.cpp - Making SEMPQs, with Windows' functions for
// resources. See SEMPQCreator.cpp for what's the same on every system.

#include "sempq/SEMPQCreator.h"
#include "core/System.h"
#include "core/CodePageText.h"
#include "core/PathText.h"
#include "core/PEResources.h"
#include "core/MPQDraftPlugin.h"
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
		// The folder, with the separator after it
		const std::string prefix = fullPath.substr(0, fileNameStart(fullPath, 0));
		if (prefix.empty() || fullPath.length() <= prefix.length())
			return false;
		const size_t nameLength = fullPath.length() - prefix.length();
		const int nDigits = (int)(nameLength < 5 ? nameLength - 1 : 4);
		if (nDigits < 1)
			return false;

		const DWORD nNames = 1u << (4 * nDigits);
		const DWORD dwStart = GetTickCount() ^ GetCurrentProcessId();
		// Access is denied for a name that's a folder, or a file being deleted, but also for every name in a folder that can't be written to, so it's only tried again a few times in a row
		DWORD nDeniedInARow = 0;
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
			nDeniedInARow = dwError == ERROR_ACCESS_DENIED ? nDeniedInARow + 1 : 0;
			if ((dwError != ERROR_FILE_EXISTS && dwError != ERROR_ALREADY_EXISTS && dwError != ERROR_ACCESS_DENIED) || nDeniedInARow >= 8)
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

// A path for LoadLibraryEx, which adds ".dll" to a file name without an extension, as the unfinished SEMPQ's is, unless it ends in a dot
static std::string libraryPath(const std::string& path)
{
	return findLastCharacterOf(fileNameOf(path, 0), ".", 0) == std::string::npos ? path + "." : path;
}

bool isSEMPQFile(const std::string& path)
{
	// Windows also loads a file that was cut off, as data
	if (!isWholeProgram(path))
		return false;

	// Loaded for its resources only, so nothing in it is run. As an image, only the program at the start of the file is mapped, and not the MPQ after it, however large that is.
	HMODULE hFile = LoadLibraryExA(libraryPath(path).c_str(), NULL, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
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

bool checkSEMPQFiles(const SEMPQCreationParams& params, CoreMessage& errorMessage)
{
	// The MPQ is optional, but if there is one, it has to be there
	if (!params.mpqPath.empty())
	{
		const DWORD dwAttributes = GetFileAttributesA(params.mpqPath.c_str());
		if (dwAttributes == INVALID_FILE_ATTRIBUTES || (dwAttributes & FILE_ATTRIBUTE_DIRECTORY))
		{
			errorMessage = CoreMessage(CoreMessageCode::MPQMissing, {utf8Path(params.mpqPath)});
			return false;
		}
	}

	if (IsOutputAnInput(params, errorMessage))
		return false;

	// Found out now, rather than once everything has been written
	if (!CanBeReplaced(params.outputPath))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantReplaceFile, {utf8Path(params.outputPath)});
		return false;
	}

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
// The steps, each of which writes to filePath, the name the SEMPQ is written
// under until it's complete. Errors name params.outputPath, which the user
// asked for.
/////////////////////////////////////////////////////////////////////////////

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
	HMODULE hStub = LoadLibraryExA(libraryPath(stubFileName).c_str(), NULL, LOAD_LIBRARY_AS_DATAFILE);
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

// The stub, with the SEMPQ's settings (0% - 5%), which is quick, so it can't be cancelled
static bool writeStubToSEMPQ(const SEMPQBinaries& binaries, const SEMPQCreationParams& params, const std::string& filePath,
	ProgressCallback progressCallback, CoreMessage& errorMessage)
{
	if (progressCallback)
		progressCallback(SEMPQCreator::WRITE_STUB_INITIAL_PROGRESS, "Writing Executable Code...\n");

	// The SEMPQ's settings, which checkSEMPQParams has found fit, by sempqTextSize, which has to agree
	std::vector<unsigned char> stubData;
	const StubSettings settings = stubSettingsFor(params, GetTickCount());
	if (!packStubData(settings, stubData) || stubData.size() != STUB_HEADER_SIZE + sempqTextSize(params.target))
	{
		errorMessage = CoreMessage(CoreMessageCode::InternalError, {"the stub's settings take another size than was checked"});
		return false;
	}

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
		&& WriteFile(hSEMPQ.get(), stubData.data(), (DWORD)stubData.size(), &dwBytesWritten, NULL)
		&& (dwBytesWritten == stubData.size()))
		bRetVal = true;	// Success
	else
	{
		errorMessage = CoreMessage(CoreMessageCode::CantWriteFile, {utf8Path(params.outputPath)});
	}

	return bRetVal;
}

// The patcher DLL and the plugins' files (5% - 20%)
static bool writePluginsToSEMPQ(const SEMPQBinaries& binaries, const SEMPQCreationParams& params, const std::string& filePath,
	ProgressCallback progressCallback, CancellationCheck cancellationCheck, CoreMessage& errorMessage)
{
	if (progressCallback)
		progressCallback(SEMPQCreator::WRITE_PLUGINS_INITIAL_PROGRESS, "Writing Plugins...\n");

	// First, extract the MPQDraft patcher DLL to a temporary file.
	// This DLL is REQUIRED for the SEMPQ to function - the stub executable
	// loads it to perform the actual patching.
	char szPatcherDLLPath[MAX_PATH + 1];
	const std::string patcherDLLPath = createTemporaryFile("MPQ");
	if (patcherDLLPath.empty() || patcherDLLPath.size() >= sizeof(szPatcherDLLPath))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantExtractPatcher);
		return false;
	}
	strcpy(szPatcherDLLPath, patcherDLLPath.c_str());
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

		if (progressCallback)
			progressCallback(SEMPQCreator::pluginsProgress(iCurModule + 1, params.pluginModules.size()), "Writing Plugins...\n");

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

		const std::string namesPath = createTemporaryFile("MQD");
		if (!namesPath.empty())
		{
			const char *szNamesPath = namesPath.c_str();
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

// The MPQ, after everything else (20% - 100%)
static bool writeMPQToSEMPQ(const SEMPQCreationParams& params, const std::string& filePath,
	ProgressCallback progressCallback, CancellationCheck cancellationCheck, CoreMessage& errorMessage)
{
	if (progressCallback)
		progressCallback(SEMPQCreator::WRITE_MPQ_INITIAL_PROGRESS, "Writing MPQ Data...\n");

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

	// Get file sizes. The SEMPQ, MPQ and all, has to stay under 4 GB, as Storm and the stub count in 32 bits.
	LARGE_INTEGER sempqSize, mpqSize;
	if (!GetFileSizeEx(hSEMPQ, &sempqSize) || !GetFileSizeEx(hMPQ, &mpqSize))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantOpenMPQ, {utf8Path(params.mpqPath)});
		return false;
	}
	if ((ULONGLONG)sempqSize.QuadPart + (ULONGLONG)mpqSize.QuadPart > 0xFFFFFFFFull)
	{
		errorMessage = CoreMessage(CoreMessageCode::MPQTooLarge, {utf8Path(params.mpqPath)});
		return false;
	}
	DWORD dwMPQOffset = (DWORD)sempqSize.QuadPart,
		dwMPQSize = (DWORD)mpqSize.QuadPart,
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
	int lastProgress = SEMPQCreator::WRITE_MPQ_INITIAL_PROGRESS;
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

		const int progress = SEMPQCreator::mpqProgress(dwTransferred, dwMPQSize);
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

	if (bRetVal && progressCallback && lastProgress != SEMPQCreator::WRITE_FINISHED)
		progressCallback(SEMPQCreator::WRITE_FINISHED, "Writing MPQ Data...\n");

	return bRetVal;
}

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
	HMODULE hProgram = LoadLibraryExA(libraryPath(filePath).c_str(), NULL, LOAD_LIBRARY_AS_DATAFILE);
	if (!hProgram)
		return false;

	EnumResourceNamesA(hProgram, MAKEINTRESOURCEA(14) /* RT_GROUP_ICON */, AddExistingResourcesByName, (LONG_PTR)&resources);
	EnumResourceNamesA(hProgram, MAKEINTRESOURCEA(3) /* RT_ICON */, AddExistingResourcesByName, (LONG_PTR)&resources);

	// The file has to be let go of before its resources can be changed
	FreeLibrary(hProgram);
	return true;
}

// The icon, from the file's data, which checkSEMPQParams has read and checked, in place of the stub's own
static bool writeIconToSEMPQ(const SEMPQCreationParams& params, const std::string& filePath, const std::vector<uint8_t>& iconData,
	ProgressCallback progressCallback, CancellationCheck cancellationCheck, CoreMessage& errorMessage)
{
	if (cancellationCheck && cancellationCheck())
	{
		errorMessage = CoreMessage(CoreMessageCode::Cancelled);
		return false;
	}

	if (progressCallback)
		progressCallback(SEMPQCreator::WRITE_STUB_INITIAL_PROGRESS + 2, "Writing Custom Icon...\n");

	const uint8_t* lpIconData = iconData.data();
	const WORD nIconCount = ((const ICONDIR*)lpIconData)->idCount;
	const ICONDIRENTRY* pIconEntries = (const ICONDIRENTRY*)(lpIconData + sizeof(ICONDIR));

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

	// Each image is a resource of its own, numbered from 1, as the icon lists them
	for (WORD i = 0; i < nIconCount && bSuccess; i++)
	{
		const ICONDIRENTRY& entry = pIconEntries[i];
		const WORD nIconId = i + 1;
		if (!UpdateResourceA(hUpdate, MAKEINTRESOURCEA(3) /* RT_ICON */, MAKEINTRESOURCEA(nIconId), wIconLanguage,
			const_cast<uint8_t*>(lpIconData + entry.dwImageOffset), entry.dwBytesInRes))
		{
			bSuccess = false;
			errorMessage = CoreMessage(CoreMessageCode::CantUpdateIcon, {std::to_string(nIconId)});
		}
	}

	// Add the icon itself, which lists the images, in place of the stub's own
	if (bSuccess)
	{
		std::vector<uint8_t> group = iconGroupFor(lpIconData);
		if (!UpdateResourceA(hUpdate, MAKEINTRESOURCEA(14) /* RT_GROUP_ICON */, MAKEINTRESOURCEA(wIconID),
			wIconLanguage, group.data(), (DWORD)group.size()))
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

/////////////////////////////////////////////////////////////////////////////
// SEMPQCreator
/////////////////////////////////////////////////////////////////////////////

bool SEMPQCreator::createSEMPQ(
	const SEMPQCreationParams& params,
	ProgressCallback progressCallback,
	CancellationCheck cancellationCheck,
	CoreMessage& errorMessage)
{
	std::vector<uint8_t> icon;
	if (!checkSEMPQParams(params, errorMessage, &icon))
		return false;

	UnfinishedSEMPQ unfinished;
	if (!unfinished.create(params.outputPath))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantCreateFile, {utf8Path(params.outputPath)});
		return false;
	}

	if (!writeStubToSEMPQ(binaries, params, unfinished.path, progressCallback, errorMessage))
		return false;
	if (!icon.empty() && !writeIconToSEMPQ(params, unfinished.path, icon, progressCallback, cancellationCheck, errorMessage))
		return false;
	if (!writePluginsToSEMPQ(binaries, params, unfinished.path, progressCallback, cancellationCheck, errorMessage))
		return false;

	if (!params.mpqPath.empty())
	{
		if (!writeMPQToSEMPQ(params, unfinished.path, progressCallback, cancellationCheck, errorMessage))
			return false;
	}
	else if (progressCallback)
		progressCallback(WRITE_MPQ_INITIAL_PROGRESS, "No MPQ specified, skipping MPQ embedding...\n");

	if (!unfinished.finish(params.outputPath))
	{
		errorMessage = CoreMessage(CoreMessageCode::CantReplaceFile, {utf8Path(params.outputPath)});
		return false;
	}

	if (progressCallback)
		progressCallback(WRITE_FINISHED, "SEMPQ created successfully!");
	return true;
}
