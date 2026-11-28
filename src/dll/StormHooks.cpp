/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// StormHooks.cpp : Storm's hooks, which put the patch MPQs first and keep the list of the MPQs
// open in the game, which new-style plugins are told of

#include "dll/GameState.h"

// MPQ-loading variables

// Whether we've loaded our patch MPQs yet
BOOL bMPQsLoaded = FALSE; // *Protected by g_csDataLock

// The ID the next MPQ opened gets. IDs start from 1, as 0 is never an MPQ's.
static DWORD dwNextMPQID = 1; // Protected by g_csDataLock

// Never freed, like hostMPQs, as the hooks can still be called after this DLL is unloaded
std::vector<MPQNOTICE> &pendingNotices = *new std::vector<MPQNOTICE>; // Protected by g_csDataLock
// Set once the plugins have loaded, and cleared as the game exits, so plugins are only told of changes in between
BOOL bTellMPQChanges = FALSE; // Protected by g_csDataLock

// Notes that an MPQ opened or closed, to tell the plugins. Call with g_csDataLock held.
static void NoteMPQChange(IN DWORD dwChange, IN const OPENMPQ &mpq, IN DWORD dwPatchIndex)
{
	if (!bTellMPQChanges)
		return;

	MPQNOTICE notice;
	notice.dwThreadID = GetCurrentThreadId();
	notice.dwChange = dwChange;
	notice.mpq = mpq;
	notice.dwPatchIndex = dwPatchIndex;
	pendingNotices.push_back(notice);
}

// The MPQs the host process has opened through our hooks. Our MPQs are loaded in MPQDraftInitialize, before any of the host's code runs, and unloaded when the host closes its last MPQ. If the host then opens an MPQ again, ours are loaded again. Handles are kept rather than counted, so that closing an MPQ we didn't see opened, such as through a function we don't hook, or a close that fails, can't unload ours early.
// Never freed: when the game exits, its own DLLs are unloaded after this one, and the hooks in their imports can still be called from them
static std::vector<OPENMPQ> &hostMPQs = *new std::vector<OPENMPQ>; // Protected by g_csDataLock
// Set while the plugins are loading. MPQs opened then are the plugins' own, as none of the host's code has run yet, so they aren't counted: a plugin that opens and closes one of its own would otherwise unload ours before the game starts.
BOOL bLoadingPlugins = FALSE; // Protected by g_csDataLock

// Notes an MPQ the host opened, by the name it was opened by, in the system code page. Call with g_csDataLock held.
static void AddHostMPQ(IN HANDLE hMPQ, IN DWORD dwKind, IN DWORD dwPriority, IN LPCSTR lpszFileName)
{
	if (bLoadingPlugins)
		return;

	OPENMPQ mpq;
	mpq.hMPQ = hMPQ;
	mpq.dwMPQID = dwNextMPQID++;
	mpq.dwKind = dwKind;
	mpq.dwPriority = dwPriority;
	mpq.fileName = lpszFileName ? ansiToUtf8(lpszFileName) : std::string();
	hostMPQs.push_back(mpq);
	NoteMPQChange(MPQDRAFT_MPQ_OPENED, mpq, MPQDRAFT_NOT_A_PATCH_MPQ);
}

// Notes that the host closed an MPQ, and unloads ours if it was the host's last. Call with g_csDataLock held.
static void RemoveHostMPQ(IN HANDLE hMPQ)
{
	std::vector<OPENMPQ>::iterator it = hostMPQs.begin();
	while (it != hostMPQs.end() && it->hMPQ != hMPQ)
		++it;
	if (it == hostMPQs.end())
		return;

	NoteMPQChange(MPQDRAFT_MPQ_CLOSED, *it, MPQDRAFT_NOT_A_PATCH_MPQ);
	hostMPQs.erase(it);
	if (hostMPQs.empty() && bMPQsLoaded)
		UnloadPatchMPQs();
}
DWORD nOpenPatchMPQs = 0; // Protected by g_csDataLock
HANDLE hOpenPatchMPQs[MAX_PATCH_MPQS]; // Protected by g_csDataLock
static DWORD dwPatchMPQIDs[MAX_PATCH_MPQS]; // Protected by g_csDataLock

// The priority the patch MPQ dwIndex is opened with
static DWORD PatchMPQPriority(IN DWORD dwIndex)
{
	return 10000 + dwIndex;
}

// The open patch MPQ dwIndex, as plugins are told of it. Call with g_csDataLock held.
static OPENMPQ DescribePatchMPQ(IN DWORD dwIndex)
{
	OPENMPQ mpq;
	mpq.hMPQ = hOpenPatchMPQs[dwIndex];
	mpq.dwMPQID = dwPatchMPQIDs[dwIndex];
	mpq.dwKind = MPQDRAFT_MPQ_PATCH;
	mpq.dwPriority = PatchMPQPriority(dwIndex);
	// The patch MPQs are opened in the order of their names in the context, which never changes
	mpq.fileName = ansiToUtf8((LPCSTR)lpPatchContext + lpPatchContext->dwMPQNamesOffset + dwIndex * MPQDRAFT_MAX_PATH);
	return mpq;
}

// Tells the plugins of the MPQs this thread has opened or closed. Call without g_csDataLock held.
void TellMPQChanges()
{
	std::vector<MPQNOTICE> notices;
	const DWORD dwThreadID = GetCurrentThreadId();

	EnterCriticalSection(&g_csDataLock);
	for (std::vector<MPQNOTICE>::iterator it = pendingNotices.begin(); it != pendingNotices.end();)
	{
		if (it->dwThreadID == dwThreadID)
		{
			notices.push_back(*it);
			it = pendingNotices.erase(it);
		}
		else
			++it;
	}
	LeaveCriticalSection(&g_csDataLock);

	for (size_t i = 0; i < notices.size(); i++)
	{
		const OPENMPQ &mpq = notices[i].mpq;
		MPQDRAFTMPQINFO2 info;
		WriteMPQInfo((BYTE *)&info, sizeof(info), mpq.dwMPQID, mpq.dwKind, mpq.dwPriority, notices[i].dwPatchIndex, mpq.fileName);
		for (DWORD iCurPlugin = 0; iCurPlugin < nNumPlugins; iCurPlugin++)
		{
			CPluginCall call(iCurPlugin, "OnMPQChange");
			pPlugins[iCurPlugin]->OnMPQChange(notices[i].dwChange, &info);
		}
	}
}
// Function pointers and other Storm stuff - constant
// Storm goes by a few different names. Normally Storm.dll, but it has also been observed to be StormAE.dll (asserts enabled) and StormBE.dll in some beta builds.
LPCSTR lpszStormNames[] = {"Storm.dll", "StormAE.dll", "StormBE.dll", NULL};
// The name and handle of Storm in this porcess
LPCSTR lpszStormName = NULL; // Constant
HMODULE hStormDLL = NULL; // Constant

// The functions themselves
SFileOpenArchivePtr SFileOpenArchive = NULL; // Constant
SFileCloseArchivePtr SFileCloseArchive = NULL; // Constant

SFileOpenFileExPtr SFileOpenFileEx = NULL; // Constant

SFileGetFileSizePtr SFileGetFileSize = NULL; // Constant
SFileReadFilePtr SFileReadFile = NULL; // Constant
SFileCloseFilePtr SFileCloseFile = NULL; // Constant

// Blizzard did something really evil in Diablo II and Warcraft III: the ordinals of new functions in Storm got out of sync. Thus we have two sets of ordinals for this one - the initial value is the one for Warcraft III.
DWORD nLoadFileEx2Ord = 0x124;	// 0x122 for Diablo 2

SFileLoadFileExPtr SFileLoadFileEx = NULL; // Constant
SFileLoadFileEx2Ptr SFileLoadFileEx2 = NULL; // Constant

SFileOpenFileAsArchivePtr SFileOpenFileAsArchive = NULL; // Constant
SFileOpenPathAsArchivePtr SFileOpenPathAsArchive = NULL; // Constant

// For the log: what a Storm call put in one of its output parameters. After a failed call it may have written nothing, and the game may have passed NULL for one it doesn't want.
template <typename T>
static T OutputIfSet(BOOL bCallSucceeded, const T* lpOutput)
{
	return (bCallSucceeded && lpOutput) ? *lpOutput : T();
}

// SFileOpenArchive: the first of the Storm MPQ functions we need to patch. Really, we're not interested in changing the way this function operates, as opening MPQs (or closing them, for that matter), doesn't affect how MPQDraft works. We hook it to reload our MPQs if the host closed all of its MPQs, which unloaded ours, and then opens one again. Our MPQs are first loaded in MPQDraftInitialize. They used to wait for the host's first SFileOpenArchive, because on Windows 9x, MPQDraftInitialize could run before Storm's DllMain had been called, and MPQDraft no longer supports Windows 9x.
BOOL WINAPI PatchOpenArchive(IN LPCSTR lpFileName, IN DWORD dwMPQPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ)
{
	QDebugWriteEntry("PatchOpenArchive(\"%s\", %lu, 0x%lX, x)", lpFileName, dwMPQPriority, dwFlags);

	BOOL bRetVal;

	// As this touches writable patcher data, we need to synchronize access
	EnterCriticalSection(&g_csDataLock);

	// If this is the first MPQ and we need to load MPQs, do so now
	if (bLoadMPQs && hostMPQs.empty() && !bMPQsLoaded)
	{
		bRetVal = LoadPatchMPQs();
		QDebugWriteEntry("PatchOpenArchive : LoadPatchMPQs returned %d", bRetVal);

		if (!bRetVal)
		{
			ShowPatchMPQError();

			MPQDraftAbort();
		}
	}

	bRetVal = SFileOpenArchive(lpFileName, dwMPQPriority, dwFlags, lphMPQ);
	// What the plugins are told of below may change the error code, and the game gets Storm's
	const DWORD dwError = GetLastError();

	if (bRetVal)
		AddHostMPQ(*lphMPQ, MPQDRAFT_MPQ_FILE, dwMPQPriority, lpFileName);
	QDebugWriteEntry("PatchOpenArchive : SFileOpenArchive returned %d, handle %p; %d MPQs open", bRetVal, OutputIfSet(bRetVal, lphMPQ), (int)hostMPQs.size());

	LeaveCriticalSection(&g_csDataLock);
	TellMPQChanges();

	SetLastError(dwError);
	return bRetVal;
}

// SFileCloseArchive. This is hooked for exactly the same reason as SFileOpenArchive: so that we know when to close our MPQs.
BOOL WINAPI PatchCloseArchive(IN HANDLE hMPQ)
{
	QDebugWriteEntry("PatchCloseArchive(%p)", hMPQ);

	// Closed under the lock, so a plugin can't be reading from it through the server meanwhile
	EnterCriticalSection(&g_csDataLock);

	BOOL bRetVal = SFileCloseArchive(hMPQ);
	const DWORD dwError = GetLastError();

	if (bRetVal)
		RemoveHostMPQ(hMPQ);
	QDebugWriteEntry("PatchCloseArchive : SFileCloseArchive returned %d; %d open MPQs", bRetVal, (int)hostMPQs.size());

	LeaveCriticalSection(&g_csDataLock);
	TellMPQChanges();

	SetLastError(dwError);
	return bRetVal;
}

// NOTE: Always redirects (Redirect SFileOpenFileEx Calls)
// Our SFileOpenArchiveEx hook. As most of the work in MPQDraft is handled by Storm itself (we're kind of viral that way), we don't exactly need to do much here. However, this function optionally takes a handle to an MPQ; if there is one, it will only load the file from that archive, which would bypass our patch MPQs. Thus we need to make sure it doesn't do that.
BOOL WINAPI PatchOpenFileEx(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, IN DWORD dwSearchScope, OUT HANDLE *lphFile)
{
	QDebugWriteEntry("PatchOpenFileEx(%p, \"%s\", 0x%lX, x)", hMPQ, lpFileName, dwSearchScope);

	// Force it to use the priority chain
	BOOL bRetVal = SFileOpenFileEx(NULL, lpFileName, dwSearchScope, lphFile);

	QDebugWriteEntry("PatchOpenFileEx : SFileOpenFileEx returned %d, handle %p", bRetVal, OutputIfSet(bRetVal, lphFile));

	return bRetVal;
}

// SFileLoadFileEx hook. This is exactly the same thing we saw in SFileOpenFileEx.
BOOL WINAPI PatchLoadFileEx(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, OUT LPVOID *lplpFileData, OUT LPDWORD lpFileSize, DWORD dwParam5, IN DWORD dwSearchScope, DWORD dwParam7)
{
	QDebugWriteEntry("PatchLoadFileEx(%p, \"%s\", %p, %p, 0x%lX, %lu, 0x%lX)", hMPQ, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7);

	BOOL bRetVal = SFileLoadFileEx(NULL, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7);

	QDebugWriteEntry("PatchLoadFileEx : SFileLoadFileEx returned %d", bRetVal);
	if (bRetVal)
		QDebugWriteEntry("PatchLoadFileEx : File loaded at %p, file size %lu", OutputIfSet(bRetVal, lplpFileData), OutputIfSet(bRetVal, lpFileSize));

	return bRetVal;
}

// And one more time, in SFileLoadFileEx2
BOOL WINAPI PatchLoadFileEx2(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, OUT LPVOID *lplpFileData, OUT LPDWORD lpFileSize, DWORD dwParam5, IN DWORD dwSearchScope, DWORD dwParam7, DWORD dwParam8)
{
	QDebugWriteEntry("PatchLoadFileEx2(%p, \"%s\", %p, %p, 0x%lX, %lu, 0x%lX, 0x%lX)", hMPQ, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7, dwParam8);

	BOOL bRetVal = SFileLoadFileEx2(NULL, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7, dwParam8);

	QDebugWriteEntry("PatchLoadFileEx2 : SFileLoadFileEx2 returned %d", bRetVal);
	if (bRetVal)
		QDebugWriteEntry("PatchLoadFileEx2 : File loaded at %p, file size %lu", OutputIfSet(bRetVal, lplpFileData), OutputIfSet(bRetVal, lpFileSize));

	return bRetVal;
}

// SFileOpenFileAsArchive. This one is like a cross between SFileOpenArchive and SFileOpenFileEx. If we're in MPQD_EXTENDED_REDIR mode, we need to make sure it uses the priority chain. But we also need to check if we're opening the first archive, so that we can open our patch archives.
BOOL WINAPI PatchOpenFileAsArchive(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpszFileName, IN DWORD dwPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ)
{
	QDebugWriteEntry("PatchOpenFileAsArchive(%p, \"%s\", %lu, 0x%lX, x)", hMPQ, lpszFileName, dwPriority, dwFlags);

	BOOL bRetVal;

	EnterCriticalSection(&g_csDataLock);

	if (bLoadMPQs && hostMPQs.empty() && !bMPQsLoaded)
	{
		bRetVal = LoadPatchMPQs();
		QDebugWriteEntry("PatchOpenFileAsArchive : LoadPatchMPQs returned %d", bRetVal);

		if (!bRetVal)
		{
			ShowPatchMPQError();

			MPQDraftAbort();
		}
	}

	if (bRedirectReads)
		hMPQ = NULL;	// Search open MPQs
	bRetVal = SFileOpenFileAsArchive(hMPQ, lpszFileName, dwPriority, dwFlags, lphMPQ);
	const DWORD dwError = GetLastError();

	if (bRetVal)
		AddHostMPQ(*lphMPQ, MPQDRAFT_MPQ_IN_MPQ, dwPriority, lpszFileName);
	QDebugWriteEntry("PatchOpenFileAsArchive : SFileOpenFileAsArchive returned %d, handle %p; %d MPQs open", bRetVal, OutputIfSet(bRetVal, lphMPQ), (int)hostMPQs.size());

	LeaveCriticalSection(&g_csDataLock);
	TellMPQChanges();

	SetLastError(dwError);
	return bRetVal;
}

// SFileOpenPathAsArchive hook. Like PatchOpenFileAsArchive, it's always hooked, to see the archive open, and only uses the priority chain in MPQD_EXTENDED_REDIR mode. We don't need to deal with loading our MPQs, because this can't be the first archive open in a process - an archive has to be opened with one of the other two functions first.
BOOL WINAPI PatchOpenPathAsArchive(IN HANDLE hParentMPQ, IN LPCSTR lpszPath, IN DWORD nArchivePriority, DWORD dwUnused, OUT HANDLE *lphChildArchive)
{
	QDebugWriteEntry("PatchOpenPathAsArchive(%p, \"%s\", %lu, 0x%lX, x)", hParentMPQ, lpszPath, nArchivePriority, dwUnused);

	if (bRedirectReads)
		hParentMPQ = NULL;	// Search open MPQs
	BOOL bRetVal = SFileOpenPathAsArchive(hParentMPQ, lpszPath, nArchivePriority, dwUnused, lphChildArchive);
	const DWORD dwError = GetLastError();

	EnterCriticalSection(&g_csDataLock);

	if (bRetVal)
		AddHostMPQ(*lphChildArchive, MPQDRAFT_MPQ_PATH, nArchivePriority, lpszPath);
	QDebugWriteEntry("PatchOpenPathAsArchive : SFileOpenPathAsArchive returned %d, handle %p; %d MPQs open", bRetVal, OutputIfSet(bRetVal, lphChildArchive), (int)hostMPQs.size());

	LeaveCriticalSection(&g_csDataLock);
	TellMPQChanges();

	SetLastError(dwError);
	return bRetVal;
}

// Opens one patch MPQ with Storm. On failure, the error is Storm's, from GetLastError.
static BOOL OpenPatchMPQ(IN LPCSTR lpszMPQName, IN DWORD dwPriority, OUT HANDLE *lphMPQ)
{
	// The 2 flag tells Storm that asynchronous (overlapped) I/O should be allowed for this archive. This can potentially slow things down for archives that don't need to support asynchronous reads, but we can't really tell how our MPQs will be used, so we have to set if for all of our MPQs.
	if (SFileOpenArchive(lpszMPQName, dwPriority, 2, lphMPQ))
		return TRUE;

	// The Storm of StarCraft 1.05 to 1.07 and Brood War 1.05 to 1.07 refuses every flag with this error, as if the MPQ had to be on a disc that isn't there, and opens the MPQ without flags. Only then, as later Storms have only been tried with the flag.
	if (GetLastError() != ERROR_INVALID_DRIVE)
		return FALSE;

	QDebugWriteEntry("OpenPatchMPQ : Storm refused the flag for \"%s\"; trying without", lpszMPQName);
	return SFileOpenArchive(lpszMPQName, dwPriority, 0, lphMPQ);
}

// The patch MPQ that LoadPatchMPQs couldn't load, and Storm's error for it
static LPCSTR lpszFailedPatchMPQ = NULL;
static DWORD dwFailedPatchMPQError = ERROR_SUCCESS;

// Tells the user which patch MPQ couldn't be loaded, and why, after LoadPatchMPQs has failed
void ShowPatchMPQError()
{
	FatalGameError(describeMPQLoadError(lpszFailedPatchMPQ ? lpszFailedPatchMPQ : "", dwFailedPatchMPQError, SystemMessage(dwFailedPatchMPQError)));
}

// Loads the patch MPQs and saves their handles in the global variables
BOOL LoadPatchMPQs()
{
	QDebugWriteEntry("LoadPatchMPQs()");

	assert(!bMPQsLoaded);
	assert(!nOpenPatchMPQs);
	assert(SFileOpenArchive);

	LPCSTR lpszMPQName = (LPCSTR)lpPatchContext + lpPatchContext->dwMPQNamesOffset;
	for (DWORD dwCurMPQ = 0; dwCurMPQ < lpPatchContext->nPatchMPQs; dwCurMPQ++)
	{
		HANDLE hMPQ;

		// Load the MPQ. What makes MPQDraft so elegant is the fact that we can preempt other MPQs simply by setting a high priority for the MPQ. That way, Storm will automatically read from our MPQs before looking at the game's own MPQs. Notice that we're giving highest priority to the ones last in the list of MPQs to load; this is more or less arbitrary.
		BOOL bRetVal = OpenPatchMPQ(lpszMPQName, PatchMPQPriority(dwCurMPQ), &hMPQ);
		QDebugWriteEntry("LoadPatchMPQs : SFileOpenArchive returned %d for \"%s\", handle %p", bRetVal, lpszMPQName, hMPQ);

		if (!bRetVal)
		{
			dwFailedPatchMPQError = GetLastError();
			lpszFailedPatchMPQ = lpszMPQName;
			QDebugWriteEntry("LoadPatchMPQs : \"%s\" could not be loaded, error %lu", lpszMPQName, dwFailedPatchMPQError);
			return FALSE;
		}

		hOpenPatchMPQs[nOpenPatchMPQs] = hMPQ;
		dwPatchMPQIDs[nOpenPatchMPQs] = dwNextMPQID++;
		NoteMPQChange(MPQDRAFT_MPQ_OPENED, DescribePatchMPQ(nOpenPatchMPQs), nOpenPatchMPQs);
		nOpenPatchMPQs++;

		lpszMPQName += MPQDRAFT_MAX_PATH;
	}

	bMPQsLoaded = TRUE;

	return TRUE;
}

// Reads a file from one MPQ only, as Server2ReadMPQFile. Returns a Windows error code, or ERROR_SUCCESS.
static DWORD ReadFileFromMPQ(IN HANDLE hMPQ, IN LPCSTR lpszFileName, OUT LPVOID lpBuffer, IN DWORD nBufferSize, OUT LPDWORD lpnFileSize)
{
	// Given an MPQ, Storm looks in that MPQ only. These are the real Storm functions, not our hooks, which would search every MPQ.
	HANDLE hFile = NULL;
	if (!SFileOpenFileEx(hMPQ, lpszFileName, 0, &hFile))
		return ERROR_FILE_NOT_FOUND;

	DWORD dwError = ERROR_SUCCESS;
	const DWORD nFileSize = SFileGetFileSize(hFile, NULL);
	if (nFileSize == INVALID_FILE_SIZE)
		dwError = ERROR_READ_FAULT;
	else
	{
		*lpnFileSize = nFileSize;
		if (lpBuffer && nFileSize > nBufferSize)
			dwError = ERROR_INSUFFICIENT_BUFFER;
		else if (lpBuffer && nFileSize)
		{
			DWORD nRead = 0;
			if (!SFileReadFile(hFile, lpBuffer, nFileSize, &nRead, NULL) || nRead != nFileSize)
				dwError = ERROR_READ_FAULT;
		}
	}

	SFileCloseFile(hFile);
	return dwError;
}

// Every open MPQ, for new-style plugins. They hold g_csDataLock while using an MPQ, so it can't close meanwhile: PatchCloseArchive and PatchExitProcess close MPQs under it.

// Writes an open MPQ in the form plugins are given it, to cbMPQInfo bytes at lpInfo
void WriteMPQInfo(OUT BYTE *lpInfo, IN DWORD cbMPQInfo, IN DWORD dwMPQID, IN DWORD dwKind, IN DWORD dwPriority, IN DWORD dwPatchIndex, IN const std::string &fileName)
{
	memset(lpInfo, 0, cbMPQInfo);
	MPQDRAFTMPQINFO2 *lpMPQ = (MPQDRAFTMPQINFO2 *)lpInfo;
	lpMPQ->dwMPQID = dwMPQID;
	lpMPQ->dwKind = dwKind;
	lpMPQ->dwPriority = dwPriority;
	lpMPQ->dwPatchIndex = dwPatchIndex;

	// Names come from the system code page, so they fit unless the game opened one by a name longer than any path. Such a name is cut short, without splitting a character.
	size_t nLength = fileName.length();
	if (nLength >= MPQDRAFT_MAX_PATH_UTF8)
	{
		nLength = MPQDRAFT_MAX_PATH_UTF8 - 1;
		while (nLength && ((unsigned char)fileName[nLength] & 0xC0) == 0x80)
			nLength--;
	}
	memcpy(lpMPQ->szFileName, fileName.data(), nLength);
	lpMPQ->szFileName[nLength] = '\0';
}

BOOL WINAPI Server2GetOpenMPQs(IN const MPQDRAFTSERVER2 *lpServer, OUT MPQDRAFTMPQINFO2 *lpMPQs, IN DWORD cbMPQInfo, IN DWORD nMaxMPQs, OUT LPDWORD lpnMPQs)
{
	if (!FindServer2(lpServer) || !lpnMPQs || (lpMPQs && cbMPQInfo < MPQDRAFTMPQINFO2_SIZE_V1))
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	EnterCriticalSection(&g_csDataLock);

	// The patch MPQs, then the host's, each in the order they were opened, so in the order of their IDs
	std::vector<const OPENMPQ *> order;
	std::vector<OPENMPQ> patchMPQs(nOpenPatchMPQs);
	for (DWORD i = 0; i < nOpenPatchMPQs; i++)
	{
		patchMPQs[i] = DescribePatchMPQ(i);
		order.push_back(&patchMPQs[i]);
	}
	for (size_t i = 0; i < hostMPQs.size(); i++)
		order.push_back(&hostMPQs[i]);

	// The highest priority first, and those with the same priority in the order they were opened
	std::stable_sort(order.begin(), order.end(), [](const OPENMPQ *a, const OPENMPQ *b) {
		return a->dwPriority != b->dwPriority ? a->dwPriority > b->dwPriority : a->dwMPQID < b->dwMPQID;
	});

	*lpnMPQs = (DWORD)order.size();
	DWORD dwError = ERROR_SUCCESS;
	if (lpMPQs && order.size() > nMaxMPQs)
		dwError = ERROR_INSUFFICIENT_BUFFER;
	else if (lpMPQs)
	{
		for (size_t i = 0; i < order.size(); i++)
		{
			const OPENMPQ *lpMPQ = order[i];
			const DWORD dwPatchIndex = lpMPQ->dwKind == MPQDRAFT_MPQ_PATCH ? (DWORD)(lpMPQ - &patchMPQs[0]) : MPQDRAFT_NOT_A_PATCH_MPQ;
			WriteMPQInfo((BYTE *)lpMPQs + i * cbMPQInfo, cbMPQInfo, lpMPQ->dwMPQID, lpMPQ->dwKind, lpMPQ->dwPriority, dwPatchIndex, lpMPQ->fileName);
		}
	}

	LeaveCriticalSection(&g_csDataLock);

	SetLastError(dwError);
	return dwError == ERROR_SUCCESS;
}

// The handle of the open MPQ with that ID, or NULL. Call with g_csDataLock held.
static HANDLE FindOpenMPQ(IN DWORD dwMPQID)
{
	if (!dwMPQID)
		return NULL;
	for (DWORD i = 0; i < nOpenPatchMPQs; i++)
	{
		if (dwPatchMPQIDs[i] == dwMPQID)
			return hOpenPatchMPQs[i];
	}
	for (size_t i = 0; i < hostMPQs.size(); i++)
	{
		if (hostMPQs[i].dwMPQID == dwMPQID)
			return hostMPQs[i].hMPQ;
	}
	return NULL;
}

BOOL WINAPI Server2ReadMPQFile(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwMPQID, IN LPCSTR lpszFileName, OUT LPVOID lpBuffer, IN DWORD nBufferSize, OUT LPDWORD lpnFileSize)
{
	if (!FindServer2(lpServer) || !lpszFileName || !lpnFileSize)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	std::string ansiName;
	if (!utf8ToAnsi(lpszFileName, ansiName))
	{
		SetLastError(ERROR_FILE_NOT_FOUND);
		return FALSE;
	}

	EnterCriticalSection(&g_csDataLock);

	DWORD dwError;
	const HANDLE hMPQ = FindOpenMPQ(dwMPQID);
	if (!hMPQ)
		dwError = ERROR_INVALID_PARAMETER;
	else if (!SFileGetFileSize || !SFileReadFile || !SFileCloseFile)
		dwError = ERROR_CALL_NOT_IMPLEMENTED;
	else
		dwError = ReadFileFromMPQ(hMPQ, ansiName.c_str(), lpBuffer, nBufferSize, lpnFileSize);

	LeaveCriticalSection(&g_csDataLock);

	QDebugWriteEntry("Server2ReadMPQFile : MPQ ID %lu, \"%s\", error %lu", dwMPQID, ansiName.c_str(), dwError);
	SetLastError(dwError);
	return dwError == ERROR_SUCCESS;
}

// Unload the patch MPQs previously loaded
BOOL UnloadPatchMPQs()
{
	QDebugWriteEntry("UnloadPatchMPQs()");

	// Unload the MPQs in the reverse of the order they were loaded in
	for (DWORD dwCurMPQ = nOpenPatchMPQs; dwCurMPQ-- > 0; )
	{
		assert(hOpenPatchMPQs[dwCurMPQ]);

		QDebugWriteEntry("UnloadPatchMPQs : Unloading MPQ slot %lu, HANDLE %p", dwCurMPQ, hOpenPatchMPQs[dwCurMPQ]);

		const OPENMPQ mpq = DescribePatchMPQ(dwCurMPQ);
		SFileCloseArchive(hOpenPatchMPQs[dwCurMPQ]);
		NoteMPQChange(MPQDRAFT_MPQ_CLOSED, mpq, dwCurMPQ);
		hOpenPatchMPQs[dwCurMPQ] = NULL;
	}

	nOpenPatchMPQs = 0;

	bMPQsLoaded = FALSE;

	return TRUE;
}
