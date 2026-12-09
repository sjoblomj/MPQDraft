/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// StormHooks.cpp : Storm's hooks, which put the patch MPQs first and keep the list of the MPQs
// open in the game, which new-style plugins are told of

#include "dll/GameState.h"

STORMSTATE g_storm;
OPENMPQS &g_mpqs = *new OPENMPQS;

// MPQ-loading variables




// Notes that an MPQ opened or closed, to tell the plugins. Call with g_csDataLock held.
static void NoteMPQChange(IN DWORD dwChange, IN const OPENMPQ &mpq, IN DWORD dwPatchIndex)
{
	RequireDataLock("NoteMPQChange");
	if (!g_mpqs.bTellMPQChanges)
		return;

	MPQNOTICE notice;
	notice.dwThreadID = GetCurrentThreadId();
	notice.dwChange = dwChange;
	notice.mpq = mpq;
	notice.dwPatchIndex = dwPatchIndex;
	g_mpqs.pendingNotices.push_back(notice);
}


// Notes an MPQ the host opened, by the name it was opened by, in the system code page. Call with g_csDataLock held.
static void AddHostMPQ(IN HANDLE hMPQ, IN DWORD dwKind, IN DWORD dwPriority, IN LPCSTR lpszFileName)
{
	RequireDataLock("AddHostMPQ");
	if (g_mpqs.bLoadingPlugins)
		return;

	OPENMPQ mpq;
	mpq.hMPQ = hMPQ;
	mpq.dwMPQID = g_mpqs.dwNextMPQID++;
	mpq.dwKind = dwKind;
	mpq.dwPriority = dwPriority;
	mpq.fileName = lpszFileName ? ansiToUtf8(lpszFileName) : std::string();
	g_mpqs.hostMPQs.push_back(mpq);
	NoteMPQChange(MPQDRAFT_MPQ_OPENED, mpq, MPQDRAFT_NOT_A_PATCH_MPQ);
}

static OPENMPQ DescribePatchMPQ(IN DWORD dwIndex);

// Notes that the host is about to close an MPQ, and if it's the host's last, that ours are too, after it. Call with g_csDataLock held.
static void NoteHostMPQClosing(IN HANDLE hMPQ)
{
	RequireDataLock("NoteHostMPQClosing");
	std::vector<OPENMPQ>::iterator it = g_mpqs.hostMPQs.begin();
	while (it != g_mpqs.hostMPQs.end() && it->hMPQ != hMPQ)
		++it;
	if (it == g_mpqs.hostMPQs.end())
		return;

	NoteMPQChange(MPQDRAFT_MPQ_CLOSING, *it, MPQDRAFT_NOT_A_PATCH_MPQ);
	if (g_mpqs.hostMPQs.size() == 1 && g_mpqs.bMPQsLoaded)
	{
		// In the order UnloadPatchMPQs closes them
		for (DWORD dwCurMPQ = g_mpqs.nOpenPatchMPQs; dwCurMPQ-- > 0; )
			NoteMPQChange(MPQDRAFT_MPQ_CLOSING, DescribePatchMPQ(dwCurMPQ), dwCurMPQ);
	}
}

// Notes that the host closed an MPQ, and unloads ours if it was the host's last. Call with g_csDataLock held.
static void RemoveHostMPQ(IN HANDLE hMPQ)
{
	RequireDataLock("RemoveHostMPQ");
	std::vector<OPENMPQ>::iterator it = g_mpqs.hostMPQs.begin();
	while (it != g_mpqs.hostMPQs.end() && it->hMPQ != hMPQ)
		++it;
	if (it == g_mpqs.hostMPQs.end())
		return;

	NoteMPQChange(MPQDRAFT_MPQ_CLOSED, *it, MPQDRAFT_NOT_A_PATCH_MPQ);
	g_mpqs.hostMPQs.erase(it);
	if (g_mpqs.hostMPQs.empty() && g_mpqs.bMPQsLoaded)
		UnloadPatchMPQs();
}

// The priority the patch MPQ dwIndex is opened with
static DWORD PatchMPQPriority(IN DWORD dwIndex)
{
	return 10000 + dwIndex;
}

// The open patch MPQ dwIndex, as plugins are told of it. Call with g_csDataLock held.
static OPENMPQ DescribePatchMPQ(IN DWORD dwIndex)
{
	RequireDataLock("DescribePatchMPQ");
	OPENMPQ mpq;
	mpq.hMPQ = g_mpqs.hOpenPatchMPQs[dwIndex];
	mpq.dwMPQID = g_mpqs.dwPatchMPQIDs[dwIndex];
	mpq.dwKind = MPQDRAFT_MPQ_PATCH;
	mpq.dwPriority = PatchMPQPriority(dwIndex);
	// The patch MPQs are opened in the order of their names in the context, which never changes
	mpq.fileName = ansiToUtf8((LPCSTR)g_patch.lpPatchContext + g_patch.lpPatchContext->dwMPQNamesOffset + dwIndex * MPQDRAFT_MAX_PATH);
	return mpq;
}

// Tells one plugin of one change
static void TellPlugin(IN DWORD iPlugin, IN const MPQNOTICE &notice)
{
	RequireNoDataLock("TellPlugin");
	const OPENMPQ &mpq = notice.mpq;
	MPQDRAFTMPQINFO2 info;
	WriteMPQInfo((BYTE *)&info, sizeof(info), mpq, notice.dwPatchIndex);
	CPluginCall call(iPlugin, "OnMPQChange");
	g_plugins.pPlugins[iPlugin]->OnMPQChange(notice.dwChange, &info);
}

// This thread's notices still to be told, taken from the list. Call with g_csDataLock held.
static std::vector<MPQNOTICE> TakeThisThreadsNotices()
{
	RequireDataLock("TakeThisThreadsNotices");
	std::vector<MPQNOTICE> notices;
	const DWORD dwThreadID = GetCurrentThreadId();
	for (std::vector<MPQNOTICE>::iterator it = g_mpqs.pendingNotices.begin(); it != g_mpqs.pendingNotices.end();)
	{
		if (it->dwThreadID == dwThreadID)
		{
			notices.push_back(*it);
			it = g_mpqs.pendingNotices.erase(it);
		}
		else
			++it;
	}
	return notices;
}

// Tells the plugins of the MPQs this thread has opened or closed. Call after releasing g_csDataLock. If this thread still holds it, the outer call that does tells them, so plugins are never told under it. It does when one of our hooks runs inside another: Storm, called with the lock held, calls a function that a plugin has hooked, and the plugin's hook opens or closes an MPQ.
//
// Every plugin is told of the changes in the order they happened. A plugin that opens or closes an MPQ in its OnMPQChange is told of that at once, before its call returns, as MPQDraftPlugin.h says; the other plugins are told of it once each has been told of the change being told.
void TellMPQChanges()
{
	if (ThisThreadHoldsDataLock())
		return;

	const DWORD dwThreadID = GetCurrentThreadId();
	CDataLock lock;
	std::vector<MPQNOTICE> notices = TakeThisThreadsNotices();
	std::map<DWORD, MPQTELLING *>::iterator itTelling = g_mpqs.tellingThreads.find(dwThreadID);
	MPQTELLING *lpOuter = itTelling != g_mpqs.tellingThreads.end() ? itTelling->second : NULL;
	MPQTELLING telling;
	if (!lpOuter && !notices.empty())
		g_mpqs.tellingThreads[dwThreadID] = &telling;
	lock.Release();

	// Inside a plugin's OnMPQChange: that plugin is told now, and the others later, by the outer call
	if (lpOuter)
	{
		const DWORD iPlugin = lpOuter->iCurrentPlugin;
		for (size_t i = 0; i < notices.size(); i++)
		{
			lpOuter->nested.push_back(std::make_pair(notices[i], iPlugin));
			TellPlugin(iPlugin, notices[i]);
		}
		return;
	}
	if (notices.empty())
		return;

	// Each change and the plugin already told of it, if any
	std::vector<std::pair<MPQNOTICE, DWORD> > queue;
	for (size_t i = 0; i < notices.size(); i++)
		queue.push_back(std::make_pair(notices[i], MAX_MPQDRAFT_PLUGINS));
	while (!queue.empty())
	{
		const std::pair<MPQNOTICE, DWORD> current = queue.front();
		queue.erase(queue.begin());
		for (DWORD iCurPlugin = 0; iCurPlugin < g_plugins.nNumPlugins; iCurPlugin++)
		{
			if (iCurPlugin == current.second)
				continue;
			telling.iCurrentPlugin = iCurPlugin;
			TellPlugin(iCurPlugin, current.first);
		}

		// What the plugins changed meanwhile comes next, before what's still to be told
		queue.insert(queue.begin(), telling.nested.begin(), telling.nested.end());
		telling.nested.clear();
	}

	CDataLock done;
	g_mpqs.tellingThreads.erase(dwThreadID);
}
// Function pointers and other Storm stuff - constant
// Storm goes by a few different names. Normally Storm.dll, but it has also been observed to be StormAE.dll (asserts enabled) and StormBE.dll in some beta builds.
LPCSTR lpszStormNames[] = {"Storm.dll", "StormAE.dll", "StormBE.dll", NULL};







// For the log: what a Storm call put in one of its output parameters. After a failed call it may have written nothing, and the game may have passed NULL for one it doesn't want.
template <typename T>
static T OutputIfSet(BOOL bCallSucceeded, const T* lpOutput)
{
	return (bCallSucceeded && lpOutput) ? *lpOutput : T();
}

// What the three hooks that open archives have in common. If the host has none open, it closed its last, and ours with it, so they're loaded again first. Storm is called with g_csDataLock held, as for closing, so that the host can't close its last MPQ on another thread, unloading ours, between Storm opening this one and its being listed. The host gets Storm's error, whatever the plugins are told of afterwards does to it.
template <typename OpenFunction>
static BOOL OpenHostMPQ(IN LPCSTR lpszHook, IN DWORD dwKind, IN DWORD dwPriority, IN LPCSTR lpszFileName, OUT HANDLE *lphMPQ, IN OpenFunction open)
{
	CDataLock lock;

	if (g_patch.bLoadMPQs && g_mpqs.hostMPQs.empty() && !g_mpqs.bMPQsLoaded)
	{
		const BOOL bLoaded = LoadPatchMPQs();
		QDebugWriteEntry("%s : LoadPatchMPQs returned %d", lpszHook, bLoaded);

		if (!bLoaded)
		{
			// The game's other threads needn't wait for the lock while the error is shown
			lock.Release();
			ShowPatchMPQError();

			MPQDraftAbort();
		}
	}

	const BOOL bRetVal = open();
	const DWORD dwError = GetLastError();

	if (bRetVal)
		AddHostMPQ(*lphMPQ, dwKind, dwPriority, lpszFileName);
	QDebugWriteEntry("%s : Storm returned %d, handle %p; %d MPQs open", lpszHook, bRetVal, OutputIfSet(bRetVal, lphMPQ), (int)g_mpqs.hostMPQs.size());

	lock.Release();
	TellMPQChanges();

	SetLastError(dwError);
	return bRetVal;
}

// SFileOpenArchive: the first of the Storm MPQ functions we need to patch. Really, we're not interested in changing the way this function operates, as opening MPQs (or closing them, for that matter), doesn't affect how MPQDraft works. We hook it to list the MPQ for plugins, and to reload our MPQs if the host closed all of its MPQs, which unloaded ours, and then opens one again (see OpenHostMPQ). Our MPQs are first loaded in MPQDraftInitialize. They used to wait for the host's first SFileOpenArchive, because on Windows 9x, MPQDraftInitialize could run before Storm's DllMain had been called, and MPQDraft no longer supports Windows 9x.
BOOL WINAPI PatchOpenArchive(IN LPCSTR lpFileName, IN DWORD dwMPQPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ)
{
	QDebugWriteEntry("PatchOpenArchive(\"%s\", %lu, 0x%lX, x)", lpFileName, dwMPQPriority, dwFlags);

	return OpenHostMPQ("PatchOpenArchive", MPQDRAFT_MPQ_FILE, dwMPQPriority, lpFileName, lphMPQ, [&]() {
		return g_storm.SFileOpenArchive(lpFileName, dwMPQPriority, dwFlags, lphMPQ);
	});
}

// SFileCloseArchive. This is hooked for exactly the same reason as SFileOpenArchive: so that we know when to close our MPQs.
BOOL WINAPI PatchCloseArchive(IN HANDLE hMPQ)
{
	QDebugWriteEntry("PatchCloseArchive(%p)", hMPQ);

	// The plugins are told first, while they can still read it
	{
		CDataLock closing;
		NoteHostMPQClosing(hMPQ);
	}
	TellMPQChanges();

	// Closed under the lock, so a plugin can't be reading from it through the server meanwhile
	CDataLock lock;

	BOOL bRetVal = g_storm.SFileCloseArchive(hMPQ);
	const DWORD dwError = GetLastError();

	if (bRetVal)
		RemoveHostMPQ(hMPQ);
	QDebugWriteEntry("PatchCloseArchive : g_storm.SFileCloseArchive returned %d; %d open MPQs", bRetVal, (int)g_mpqs.hostMPQs.size());

	lock.Release();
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
	BOOL bRetVal = g_storm.SFileOpenFileEx(NULL, lpFileName, dwSearchScope, lphFile);

	QDebugWriteEntry("PatchOpenFileEx : g_storm.SFileOpenFileEx returned %d, handle %p", bRetVal, OutputIfSet(bRetVal, lphFile));

	return bRetVal;
}

// SFileLoadFileEx hook. This is exactly the same thing we saw in SFileOpenFileEx.
BOOL WINAPI PatchLoadFileEx(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, OUT LPVOID *lplpFileData, OUT LPDWORD lpFileSize, DWORD dwParam5, IN DWORD dwSearchScope, DWORD dwParam7)
{
	QDebugWriteEntry("PatchLoadFileEx(%p, \"%s\", %p, %p, 0x%lX, %lu, 0x%lX)", hMPQ, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7);

	BOOL bRetVal = g_storm.SFileLoadFileEx(NULL, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7);

	QDebugWriteEntry("PatchLoadFileEx : g_storm.SFileLoadFileEx returned %d", bRetVal);
	if (bRetVal)
		QDebugWriteEntry("PatchLoadFileEx : File loaded at %p, file size %lu", OutputIfSet(bRetVal, lplpFileData), OutputIfSet(bRetVal, lpFileSize));

	return bRetVal;
}

// And one more time, in SFileLoadFileEx2
BOOL WINAPI PatchLoadFileEx2(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpFileName, OUT LPVOID *lplpFileData, OUT LPDWORD lpFileSize, DWORD dwParam5, IN DWORD dwSearchScope, DWORD dwParam7, DWORD dwParam8)
{
	QDebugWriteEntry("PatchLoadFileEx2(%p, \"%s\", %p, %p, 0x%lX, %lu, 0x%lX, 0x%lX)", hMPQ, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7, dwParam8);

	BOOL bRetVal = g_storm.SFileLoadFileEx2(NULL, lpFileName, lplpFileData, lpFileSize, dwParam5, dwSearchScope, dwParam7, dwParam8);

	QDebugWriteEntry("PatchLoadFileEx2 : g_storm.SFileLoadFileEx2 returned %d", bRetVal);
	if (bRetVal)
		QDebugWriteEntry("PatchLoadFileEx2 : File loaded at %p, file size %lu", OutputIfSet(bRetVal, lplpFileData), OutputIfSet(bRetVal, lpFileSize));

	return bRetVal;
}

// SFileOpenFileAsArchive. This one is like a cross between SFileOpenArchive and SFileOpenFileEx. If we're in MPQD_EXTENDED_REDIR mode, we need to make sure it uses the priority chain. But we also need to check if we're opening the first archive, so that we can open our patch archives.
BOOL WINAPI PatchOpenFileAsArchive(IN OPTIONAL HANDLE hMPQ, IN LPCSTR lpszFileName, IN DWORD dwPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ)
{
	QDebugWriteEntry("PatchOpenFileAsArchive(%p, \"%s\", %lu, 0x%lX, x)", hMPQ, lpszFileName, dwPriority, dwFlags);

	if (g_patch.bRedirectReads)
		hMPQ = NULL;	// Search open MPQs
	return OpenHostMPQ("PatchOpenFileAsArchive", MPQDRAFT_MPQ_IN_MPQ, dwPriority, lpszFileName, lphMPQ, [&]() {
		return g_storm.SFileOpenFileAsArchive(hMPQ, lpszFileName, dwPriority, dwFlags, lphMPQ);
	});
}

// SFileOpenPathAsArchive hook. Like PatchOpenFileAsArchive, it's always hooked, to see the archive open, and only uses the priority chain in MPQD_EXTENDED_REDIR mode. The parent has to be open already, so ours are normally open too, unless the host closed every MPQ we saw it open and kept the parent through a function we don't hook.
BOOL WINAPI PatchOpenPathAsArchive(IN HANDLE hParentMPQ, IN LPCSTR lpszPath, IN DWORD nArchivePriority, DWORD dwUnused, OUT HANDLE *lphChildArchive)
{
	QDebugWriteEntry("PatchOpenPathAsArchive(%p, \"%s\", %lu, 0x%lX, x)", hParentMPQ, lpszPath, nArchivePriority, dwUnused);

	if (g_patch.bRedirectReads)
		hParentMPQ = NULL;	// Search open MPQs
	return OpenHostMPQ("PatchOpenPathAsArchive", MPQDRAFT_MPQ_PATH, nArchivePriority, lpszPath, lphChildArchive, [&]() {
		return g_storm.SFileOpenPathAsArchive(hParentMPQ, lpszPath, nArchivePriority, dwUnused, lphChildArchive);
	});
}

// Opens one patch MPQ with Storm. On failure, the error is Storm's, from GetLastError.
static BOOL OpenPatchMPQ(IN LPCSTR lpszMPQName, IN DWORD dwPriority, OUT HANDLE *lphMPQ)
{
	// The 2 flag tells Storm that asynchronous (overlapped) I/O should be allowed for this archive. This can potentially slow things down for archives that don't need to support asynchronous reads, but we can't really tell how our MPQs will be used, so we have to set if for all of our MPQs.
	if (g_storm.SFileOpenArchive(lpszMPQName, dwPriority, 2, lphMPQ))
		return TRUE;

	// The Storm of StarCraft 1.05 to 1.07 and Brood War 1.05 to 1.07 refuses every flag with this error, as if the MPQ had to be on a disc that isn't there, and opens the MPQ without flags. Only then, as later Storms have only been tried with the flag.
	if (GetLastError() != ERROR_INVALID_DRIVE)
		return FALSE;

	QDebugWriteEntry("OpenPatchMPQ : Storm refused the flag for \"%s\"; trying without", lpszMPQName);
	return g_storm.SFileOpenArchive(lpszMPQName, dwPriority, 0, lphMPQ);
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
	RequireDataLock("LoadPatchMPQs");

	assert(!g_mpqs.bMPQsLoaded);
	assert(!g_mpqs.nOpenPatchMPQs);
	assert(g_storm.SFileOpenArchive);

	LPCSTR lpszMPQName = (LPCSTR)g_patch.lpPatchContext + g_patch.lpPatchContext->dwMPQNamesOffset;
	for (DWORD dwCurMPQ = 0; dwCurMPQ < g_patch.lpPatchContext->nPatchMPQs; dwCurMPQ++)
	{
		HANDLE hMPQ;

		// Load the MPQ. What makes MPQDraft so elegant is the fact that we can preempt other MPQs simply by setting a high priority for the MPQ. That way, Storm will automatically read from our MPQs before looking at the game's own MPQs. Notice that we're giving highest priority to the ones last in the list of MPQs to load; this is more or less arbitrary.
		BOOL bRetVal = OpenPatchMPQ(lpszMPQName, PatchMPQPriority(dwCurMPQ), &hMPQ);
		QDebugWriteEntry("LoadPatchMPQs : g_storm.SFileOpenArchive returned %d for \"%s\", handle %p", bRetVal, lpszMPQName, hMPQ);

		if (!bRetVal)
		{
			dwFailedPatchMPQError = GetLastError();
			lpszFailedPatchMPQ = lpszMPQName;
			QDebugWriteEntry("LoadPatchMPQs : \"%s\" could not be loaded, error %lu", lpszMPQName, dwFailedPatchMPQError);
			return FALSE;
		}

		g_mpqs.hOpenPatchMPQs[g_mpqs.nOpenPatchMPQs] = hMPQ;
		g_mpqs.dwPatchMPQIDs[g_mpqs.nOpenPatchMPQs] = g_mpqs.dwNextMPQID++;
		NoteMPQChange(MPQDRAFT_MPQ_OPENED, DescribePatchMPQ(g_mpqs.nOpenPatchMPQs), g_mpqs.nOpenPatchMPQs);
		g_mpqs.nOpenPatchMPQs++;

		lpszMPQName += MPQDRAFT_MAX_PATH;
	}

	g_mpqs.bMPQsLoaded = TRUE;

	return TRUE;
}

// Reads a file from one MPQ only, as Server2ReadMPQFile. Returns a Windows error code, or ERROR_SUCCESS.
static DWORD ReadFileFromMPQ(IN HANDLE hMPQ, IN LPCSTR lpszFileName, OUT LPVOID lpBuffer, IN DWORD nBufferSize, OUT LPDWORD lpnFileSize)
{
	// Given an MPQ, Storm looks in that MPQ only. These are the real Storm functions, not our hooks, which would search every MPQ.
	HANDLE hFile = NULL;
	if (!g_storm.SFileOpenFileEx(hMPQ, lpszFileName, 0, &hFile))
		return ERROR_FILE_NOT_FOUND;

	DWORD dwError = ERROR_SUCCESS;
	const DWORD nFileSize = g_storm.SFileGetFileSize(hFile, NULL);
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
			if (!g_storm.SFileReadFile(hFile, lpBuffer, nFileSize, &nRead, NULL) || nRead != nFileSize)
				dwError = ERROR_READ_FAULT;
		}
	}

	g_storm.SFileCloseFile(hFile);
	return dwError;
}

// Every open MPQ, for new-style plugins. They hold g_csDataLock while using an MPQ, so it can't close meanwhile: PatchCloseArchive and PatchExitProcess close MPQs under it.

// Writes an open MPQ in the form plugins are given it, to cbMPQInfo bytes at lpInfo
void WriteMPQInfo(OUT BYTE *lpInfo, IN DWORD cbMPQInfo, IN const OPENMPQ &mpq, IN DWORD dwPatchIndex)
{
	memset(lpInfo, 0, cbMPQInfo);
	MPQDRAFTMPQINFO2 *lpMPQ = (MPQDRAFTMPQINFO2 *)lpInfo;
	lpMPQ->dwMPQID = mpq.dwMPQID;
	lpMPQ->dwKind = mpq.dwKind;
	lpMPQ->dwPriority = mpq.dwPriority;
	lpMPQ->dwPatchIndex = dwPatchIndex;
	lpMPQ->hMPQ = mpq.hMPQ;
	const std::string &fileName = mpq.fileName;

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

	CDataLock lock;

	// The patch MPQs, then the host's, each in the order they were opened, so in the order of their IDs
	std::vector<const OPENMPQ *> order;
	std::vector<OPENMPQ> patchMPQs(g_mpqs.nOpenPatchMPQs);
	for (DWORD i = 0; i < g_mpqs.nOpenPatchMPQs; i++)
	{
		patchMPQs[i] = DescribePatchMPQ(i);
		order.push_back(&patchMPQs[i]);
	}
	for (size_t i = 0; i < g_mpqs.hostMPQs.size(); i++)
		order.push_back(&g_mpqs.hostMPQs[i]);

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
			WriteMPQInfo((BYTE *)lpMPQs + i * cbMPQInfo, cbMPQInfo, *lpMPQ, dwPatchIndex);
		}
	}

	lock.Release();

	SetLastError(dwError);
	return dwError == ERROR_SUCCESS;
}

// The handle of the open MPQ with that ID, or NULL. Call with g_csDataLock held.
static HANDLE FindOpenMPQ(IN DWORD dwMPQID)
{
	RequireDataLock("FindOpenMPQ");
	if (!dwMPQID)
		return NULL;
	for (DWORD i = 0; i < g_mpqs.nOpenPatchMPQs; i++)
	{
		if (g_mpqs.dwPatchMPQIDs[i] == dwMPQID)
			return g_mpqs.hOpenPatchMPQs[i];
	}
	for (size_t i = 0; i < g_mpqs.hostMPQs.size(); i++)
	{
		if (g_mpqs.hostMPQs[i].dwMPQID == dwMPQID)
			return g_mpqs.hostMPQs[i].hMPQ;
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

	CDataLock lock;

	DWORD dwError;
	const HANDLE hMPQ = FindOpenMPQ(dwMPQID);
	if (!hMPQ)
		dwError = ERROR_INVALID_PARAMETER;
	else if (!g_storm.SFileGetFileSize || !g_storm.SFileReadFile || !g_storm.SFileCloseFile)
		dwError = ERROR_CALL_NOT_IMPLEMENTED;
	else
		dwError = ReadFileFromMPQ(hMPQ, ansiName.c_str(), lpBuffer, nBufferSize, lpnFileSize);

	lock.Release();
	// Of an MPQ that a plugin's hook opened or closed while Storm read the file
	TellMPQChanges();

	QDebugWriteEntry("Server2ReadMPQFile : MPQ ID %lu, \"%s\", error %lu", dwMPQID, ansiName.c_str(), dwError);
	SetLastError(dwError);
	return dwError == ERROR_SUCCESS;
}

// Unload the patch MPQs previously loaded
BOOL UnloadPatchMPQs()
{
	QDebugWriteEntry("UnloadPatchMPQs()");
	RequireDataLock("UnloadPatchMPQs");

	// Unload the MPQs in the reverse of the order they were loaded in
	for (DWORD dwCurMPQ = g_mpqs.nOpenPatchMPQs; dwCurMPQ-- > 0; )
	{
		assert(g_mpqs.hOpenPatchMPQs[dwCurMPQ]);

		QDebugWriteEntry("UnloadPatchMPQs : Unloading MPQ slot %lu, HANDLE %p", dwCurMPQ, g_mpqs.hOpenPatchMPQs[dwCurMPQ]);

		const OPENMPQ mpq = DescribePatchMPQ(dwCurMPQ);
		g_storm.SFileCloseArchive(g_mpqs.hOpenPatchMPQs[dwCurMPQ]);
		NoteMPQChange(MPQDRAFT_MPQ_CLOSED, mpq, dwCurMPQ);
		g_mpqs.hOpenPatchMPQs[dwCurMPQ] = NULL;
	}

	g_mpqs.nOpenPatchMPQs = 0;

	g_mpqs.bMPQsLoaded = FALSE;

	return TRUE;
}
