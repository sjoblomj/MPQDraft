/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Tests of the patcher DLL's game side without a game: the list of open MPQs,
// the chains of hooks plugins make, and the reports, called directly, with a
// fake Storm in g_storm. KernelTests runs the same code in a dummy game.

#include "dll/GameState.h"
#include "core/PluginLoader.h"
#include <QtTest>
#include <QDir>
#include <QTemporaryDir>
#include <map>
#include <thread>
#include <string>
#include <vector>

// A fake Storm: archives by handle, with their names, and what it was asked
static std::map<HANDLE, std::string> openArchives;
static std::vector<std::string> openedNames;
static UINT_PTR nNextArchive = 0x100;

static BOOL WINAPI FakeOpenArchive(IN LPCSTR lpFileName, IN DWORD, IN DWORD, OUT HANDLE *lphMPQ)
{
	*lphMPQ = (HANDLE)nNextArchive++;
	openArchives[*lphMPQ] = lpFileName;
	openedNames.push_back(lpFileName);
	SetLastError(ERROR_SUCCESS);
	return TRUE;
}

static BOOL WINAPI FakeCloseArchive(IN HANDLE hMPQ)
{
	if (!openArchives.erase(hMPQ))
	{
		SetLastError(ERROR_INVALID_HANDLE);
		return FALSE;
	}
	return TRUE;
}

// A plugin's hook on a function Storm calls as it opens an MPQ, which itself
// opens another, while MPQDraft is in its own hook on the first open
static bool bOpenAnotherInside = false;

static BOOL WINAPI FakeOpenArchiveOpeningAnother(IN LPCSTR lpFileName, IN DWORD dwPriority, IN DWORD dwFlags, OUT HANDLE *lphMPQ)
{
	if (bOpenAnotherInside)
	{
		bOpenAnotherInside = false;
		HANDLE hInner;
		PatchOpenArchive("C:\\Plugin\\inner.mpq", 500, 0, &hInner);
	}
	return FakeOpenArchive(lpFileName, dwPriority, dwFlags, lphMPQ);
}

// Archives opened from a path inside another, as SFileOpenPathAsArchive does
static BOOL WINAPI FakeOpenPathAsArchive(IN HANDLE, IN LPCSTR lpszPath, IN DWORD dwPriority, IN DWORD dwUnused, OUT HANDLE *lphChild)
{
	return FakeOpenArchive(lpszPath, dwPriority, dwUnused, lphChild);
}

static BOOL WINAPI FakeRefusePathAsArchive(IN HANDLE, IN LPCSTR, IN DWORD, IN DWORD, OUT HANDLE *)
{
	SetLastError(ERROR_FILE_NOT_FOUND);
	return FALSE;
}

// Another thread closing the game's last MPQ while Storm opens one from a
// path. Storm waits for it for half a second, as long as it would ever take,
// and notes whether it finished meanwhile.
static HANDLE hClosedMeanwhile = NULL;
static std::thread closer;
static bool bClosedWhileOpening = false;

static BOOL WINAPI FakeOpenPathAsArchiveWhileClosing(IN HANDLE hParent, IN LPCSTR lpszPath, IN DWORD dwPriority, IN DWORD dwUnused, OUT HANDLE *lphChild)
{
	HANDLE hClosed = CreateEventA(NULL, TRUE, FALSE, NULL);
	closer = std::thread([hClosed]() {
		PatchCloseArchive(hClosedMeanwhile);
		SetEvent(hClosed);
	});
	bClosedWhileOpening = WaitForSingleObject(hClosed, 500) == WAIT_OBJECT_0;
	CloseHandle(hClosed);
	return FakeOpenPathAsArchive(hParent, lpszPath, dwPriority, dwUnused, lphChild);
}

// The rules on g_csDataLock that were broken, as RequireDataLock and RequireNoDataLock note them
static QStringList brokenLockRules;

static void NoteBrokenLockRule(IN LPCSTR lpszFunction, IN BOOL bHeld)
{
	brokenLockRules << QString("%1 %2").arg(lpszFunction, bHeld ? "with the lock" : "without the lock");
}

// Whether this thread holds g_csDataLock
static bool holdsDataLock()
{
	return g_csDataLock.OwningThread == (HANDLE)(ULONG_PTR)GetCurrentThreadId();
}

// A new-style plugin that notes what it's told of MPQs, and whether MPQDraft held its lock then
class NoticePlugin : public CPlugin
{
public:
	QStringList notices;
	bool bToldUnderLock = false;
	// The handles it was given, and whether Storm still had each open when it was told
	std::vector<HANDLE> handles;
	std::vector<bool> stillOpen;

	bool IsNewStyle() const override { return true; }
	bool CanPatchExecutable(const std::string &, std::string &) override { return true; }
	bool Configure(HWND) override { return false; }
	void CheckReady(const MPQDRAFTREADINESS2 *) override {}
	DWORD CountModules() override { return 0; }
	bool GetModules(std::vector<MPQDRAFTPLUGINMODULE> &, std::string &) override { return true; }
	bool Initialize() override { return true; }
	void OnGameExit() override {}
	void OnMPQChange(DWORD dwChange, const MPQDRAFTMPQINFO2 *lpMPQ) override
	{
		notices << QString("%1 %2").arg(dwChange == MPQDRAFT_MPQ_OPENED ? "opened" : dwChange == MPQDRAFT_MPQ_CLOSING ? "closing" : "closed",
			QString::fromUtf8(lpMPQ->szFileName));
		handles.push_back(lpMPQ->hMPQ);
		stillOpen.push_back(openArchives.count(lpMPQ->hMPQ) != 0);
		if (holdsDataLock())
			bToldUnderLock = true;
	}
	bool WantsGameWindow() const override { return false; }
	void OnGameWindow(HWND) override {}
	bool HasPrepareGame() const override { return false; }
	bool PrepareGame(const MPQDRAFTLAUNCH2 *) override { return true; }
};

// One that opens another MPQ, once, as it's told of the first, and notes
// whether what it's told of next came before it had returned
class OpeningPlugin : public NoticePlugin
{
public:
	bool bOpenOnce = true;
	bool bInside = false;
	void OnMPQChange(DWORD dwChange, const MPQDRAFTMPQINFO2 *lpMPQ) override
	{
		NoticePlugin::OnMPQChange(dwChange, lpMPQ);
		if (bInside)
			notices.last() += " (inside)";
		if (bOpenOnce)
		{
			bOpenOnce = false;
			bInside = true;
			HANDLE hOther;
			PatchOpenArchive("C:\\Plugin\\other.mpq", 500, 0, &hOther);
			bInside = false;
		}
	}
};

// Hooks a plugin could make on TestHelper.dll's TestHelperValue
static int hookA() { return 1; }
static int hookB() { return 2; }

class GameSideTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;
	// The patch context the patch MPQs are named in
	std::vector<BYTE> context;

	// What a plugin sees of the open MPQs: the file names, highest priority first
	static QStringList listedMPQs()
	{
		DWORD nMPQs = 0;
		if (!Server2GetOpenMPQs(&g_plugins.PluginServers2[0].server, NULL, 0, 0, &nMPQs))
			return {"(failed)"};
		std::vector<MPQDRAFTMPQINFO2> infos(nMPQs);
		if (nMPQs && !Server2GetOpenMPQs(&g_plugins.PluginServers2[0].server, infos.data(), sizeof(MPQDRAFTMPQINFO2), nMPQs, &nMPQs))
			return {"(failed)"};
		QStringList names;
		for (const MPQDRAFTMPQINFO2& info : infos)
			names << QString::fromUtf8(info.szFileName);
		return names;
	}

	// A patch context with these patch MPQs, as LoadPatchMPQs reads them
	void setPatchMPQs(const std::vector<std::string>& mpqs)
	{
		context.assign(sizeof(MPQDRAFTPATCHCONTEXT) + mpqs.size() * MPQDRAFT_MAX_PATH, 0);
		MPQDRAFTPATCHCONTEXT* lpContext = (MPQDRAFTPATCHCONTEXT*)context.data();
		lpContext->dwSize = (DWORD)context.size();
		lpContext->nPatchMPQs = (DWORD)mpqs.size();
		lpContext->dwMPQNamesOffset = sizeof(MPQDRAFTPATCHCONTEXT);
		for (size_t i = 0; i < mpqs.size(); i++)
			strcpy((char*)context.data() + sizeof(MPQDRAFTPATCHCONTEXT) + i * MPQDRAFT_MAX_PATH, mpqs[i].c_str());
		g_patch.lpPatchContext = lpContext;
		g_patch.bLoadMPQs = TRUE;
	}

	std::string inTemp(const char* name) const
	{
		return QDir::toNativeSeparators(tempDir->path() + "/" + name).toLocal8Bit().toStdString();
	}

private slots:
	void initTestCase()
	{
		// As DllMain does
		InitializeCriticalSection(&g_csDataLock);
		InitializeCriticalSection(&g_csHookLock);
	}

	void init()
	{
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
		g_patch = PROCESSPATCH();
		g_storm = STORMSTATE();
		g_mpqs = OPENMPQS();
		g_crashReport.dwReportingThread = 0;
		g_crashReport.bReported = FALSE;
		g_plugins.nNumPlugins = 0;
		g_plugins.pluginTexts.clear();
		memset((void*)&g_hooks, 0, sizeof(g_hooks));
		g_storm.SFileOpenArchive = FakeOpenArchive;
		g_storm.SFileCloseArchive = FakeCloseArchive;
		openArchives.clear();
		openedNames.clear();
		brokenLockRules.clear();
		g_pfnLockRuleBroken = NoteBrokenLockRule;
	}

	// Every function that needs g_csDataLock held, or not held, was called so
	void cleanup()
	{
		g_pfnLockRuleBroken = NULL;
		QCOMPARE(brokenLockRules, QStringList());
	}

	// --- The open MPQs --------------------------------------------------------

	void theGamesMPQsAreListedHighestPriorityFirst()
	{
		HANDLE hLow, hHigh, hSame;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hLow));
		QVERIFY(PatchOpenArchive("C:\\Game\\BrooDat.mpq", 3000, 0, &hHigh));
		QVERIFY(PatchOpenArchive("C:\\Game\\Patch_rt.mpq", 3000, 0, &hSame));
		// Of the same priority, the one opened first comes first
		QCOMPARE(listedMPQs(), QStringList({"C:\\Game\\BrooDat.mpq", "C:\\Game\\Patch_rt.mpq", "C:\\Game\\StarDat.mpq"}));

		QVERIFY(PatchCloseArchive(hHigh));
		QCOMPARE(listedMPQs(), QStringList({"C:\\Game\\Patch_rt.mpq", "C:\\Game\\StarDat.mpq"}));
	}

	// An ID is never given again, so plugins can tell a reopened MPQ from the one before
	void anMPQOpenedAgainHasANewID()
	{
		HANDLE hMPQ;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hMPQ));
		const DWORD dwFirst = g_mpqs.hostMPQs[0].dwMPQID;
		QVERIFY(PatchCloseArchive(hMPQ));
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hMPQ));
		QVERIFY(g_mpqs.hostMPQs[0].dwMPQID > dwFirst);
	}

	// Storm's error is the game's, and nothing is listed or removed
	void aCloseStormRefusesChangesNothing()
	{
		HANDLE hMPQ;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hMPQ));
		QVERIFY(!PatchCloseArchive((HANDLE)0x1));
		QCOMPARE(GetLastError(), (DWORD)ERROR_INVALID_HANDLE);
		QCOMPARE(listedMPQs(), QStringList({"C:\\Game\\StarDat.mpq"}));
	}

	// Ours open before the game's first, at a priority above any of the game's, and close after its last
	void thePatchMPQsAreOpenWhileTheGameHasOneOpen()
	{
		setPatchMPQs({"C:\\Mod\\low.mpq", "C:\\Mod\\high.mpq"});
		HANDLE hFirst, hSecond;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hFirst));
		QCOMPARE(openedNames, std::vector<std::string>({"C:\\Mod\\low.mpq", "C:\\Mod\\high.mpq", "C:\\Game\\StarDat.mpq"}));
		// Later ones have the higher priority
		QCOMPARE(listedMPQs(), QStringList({"C:\\Mod\\high.mpq", "C:\\Mod\\low.mpq", "C:\\Game\\StarDat.mpq"}));

		QVERIFY(PatchOpenArchive("C:\\Game\\BrooDat.mpq", 2000, 0, &hSecond));
		QCOMPARE((int)openedNames.size(), 4);
		QVERIFY(PatchCloseArchive(hFirst));
		QCOMPARE((int)openArchives.size(), 3);

		// The game's last
		QVERIFY(PatchCloseArchive(hSecond));
		QVERIFY(openArchives.empty());
		QVERIFY(!g_mpqs.bMPQsLoaded);
		QCOMPARE(listedMPQs(), QStringList());

		// And again, if the game opens one again
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hFirst));
		QCOMPARE((int)openArchives.size(), 3);
	}

	// Storm opens an archive with the lock held, so the game's last MPQ can't
	// be closed meanwhile, on another thread, which would unload ours while
	// the new one is open. Ours are loaded again only once the game has none.
	void anArchiveOpenedFromAPathKeepsThePatchMPQsOpen()
	{
		setPatchMPQs({"C:\\Mod\\mod.mpq"});
		HANDLE hParent, hChild;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hParent));
		g_storm.SFileOpenPathAsArchive = FakeOpenPathAsArchiveWhileClosing;
		hClosedMeanwhile = hParent;

		QVERIFY(PatchOpenPathAsArchive(hParent, "Inner\\inner.mpq", 2000, 0, &hChild));
		closer.join();

		QVERIFY(!bClosedWhileOpening);
		QVERIFY(g_mpqs.bMPQsLoaded);
		QCOMPARE(listedMPQs(), QStringList({"C:\\Mod\\mod.mpq", "Inner\\inner.mpq"}));
	}

	// As with the other two, in case the game closed all of its MPQs, and with
	// them ours, but kept the parent open through a function we don't hook
	void anArchiveOpenedFromAPathLoadsThePatchMPQsIfNoneAreOpen()
	{
		setPatchMPQs({"C:\\Mod\\mod.mpq"});
		g_storm.SFileOpenPathAsArchive = FakeOpenPathAsArchive;
		HANDLE hChild;
		QVERIFY(PatchOpenPathAsArchive((HANDLE)0x1, "Inner\\inner.mpq", 2000, 0, &hChild));
		QCOMPARE(openedNames, std::vector<std::string>({"C:\\Mod\\mod.mpq", "Inner\\inner.mpq"}));
		QCOMPARE(listedMPQs(), QStringList({"C:\\Mod\\mod.mpq", "Inner\\inner.mpq"}));
	}

	// The game's error is Storm's, whatever the plugins are told of afterwards
	void anArchiveStormRefusesKeepsStormsError()
	{
		g_storm.SFileOpenPathAsArchive = FakeRefusePathAsArchive;
		HANDLE hChild = NULL;
		QVERIFY(!PatchOpenPathAsArchive((HANDLE)0x1, "Inner\\missing.mpq", 2000, 0, &hChild));
		QCOMPARE(GetLastError(), (DWORD)ERROR_FILE_NOT_FOUND);
		QVERIFY(g_mpqs.hostMPQs.empty());
	}

	// --- The rules on the lock -----------------------------------------------

	// What's only for a thread that holds the lock says so when it doesn't
	void aFunctionNeedingTheLockSaysSoWithoutIt()
	{
		setPatchMPQs({"C:\\Mod\\mod.mpq"});
		QVERIFY(LoadPatchMPQs());
		QVERIFY(UnloadPatchMPQs());
		// And the functions they call that need it too
		QVERIFY2(brokenLockRules.contains("LoadPatchMPQs without the lock"), qPrintable(brokenLockRules.join(", ")));
		QVERIFY2(brokenLockRules.contains("UnloadPatchMPQs without the lock"), qPrintable(brokenLockRules.join(", ")));
		brokenLockRules.clear();
	}

	// Looking for Storm waits for the loader lock, which a thread holding
	// g_csDataLock mustn't
	void lookingForStormWithTheLockSaysSo()
	{
		g_storm.bStormPending = TRUE;
		EnterCriticalSection(&g_csDataLock);
		LocateLateStorm();
		LeaveCriticalSection(&g_csDataLock);
		QCOMPARE(brokenLockRules, QStringList({"LocateLateStorm with the lock"}));
		brokenLockRules.clear();
	}

	void theGuardHoldsTheLockUntilReleased()
	{
		{
			CDataLock lock;
			QVERIFY(holdsDataLock());
			lock.Release();
			QVERIFY(!holdsDataLock());
			// Released once only
		}
		QVERIFY(!holdsDataLock());
		{
			CDataLock lock;
			QVERIFY(holdsDataLock());
		}
		QVERIFY(!holdsDataLock());
	}

	// A plugin's own MPQs, opened as it loads, don't count as the game's
	void MPQsOpenedWhilePluginsLoadAreNotTheGames()
	{
		setPatchMPQs({"C:\\Mod\\mod.mpq"});
		g_mpqs.bLoadingPlugins = TRUE;
		HANDLE hOwn;
		g_mpqs.bMPQsLoaded = TRUE;
		QVERIFY(PatchOpenArchive("C:\\Plugin\\own.mpq", 500, 0, &hOwn));
		QVERIFY(g_mpqs.hostMPQs.empty());
		QVERIFY(PatchCloseArchive(hOwn));
		QVERIFY(g_mpqs.bMPQsLoaded);
	}

	// A plugin's hook on a function that Storm calls, such as CreateFileA, runs
	// while MPQDraft holds its lock. An MPQ it opens there is still only told of
	// once the lock has been released, as MPQDraftPlugin.h says.
	void anMPQOpenedInsideAHookIsToldOfOnceTheLockIsReleased()
	{
		NoticePlugin plugin;
		g_plugins.pPlugins[0] = &plugin;
		g_plugins.nNumPlugins = 1;
		g_mpqs.bTellMPQChanges = TRUE;
		g_storm.SFileOpenArchive = FakeOpenArchiveOpeningAnother;
		bOpenAnotherInside = true;

		HANDLE hMPQ;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hMPQ));
		g_plugins.nNumPlugins = 0;
		g_plugins.pPlugins[0] = NULL;

		QCOMPARE(plugin.notices, QStringList({"opened C:\\Plugin\\inner.mpq", "opened C:\\Game\\StarDat.mpq"}));
		QVERIFY(!plugin.bToldUnderLock);
		QVERIFY(!holdsDataLock());
	}

	void aCloseInsideAHookIsToldOfOnceTheLockIsReleased()
	{
		NoticePlugin plugin;
		g_plugins.pPlugins[0] = &plugin;
		g_plugins.nNumPlugins = 1;
		g_mpqs.bTellMPQChanges = TRUE;

		HANDLE hMPQ, hInner;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hMPQ));
		QVERIFY(PatchOpenArchive("C:\\Plugin\\inner.mpq", 500, 0, &hInner));
		plugin.notices.clear();

		// As if from a hook while the game's open holds the lock
		EnterCriticalSection(&g_csDataLock);
		QVERIFY(PatchCloseArchive(hInner));
		QVERIFY(plugin.notices.isEmpty());
		LeaveCriticalSection(&g_csDataLock);

		// The next of MPQDraft's hooks on this thread to release the lock tells it,
		// that it was closing too, though it has closed by then
		QVERIFY(PatchCloseArchive(hMPQ));
		g_plugins.nNumPlugins = 0;
		g_plugins.pPlugins[0] = NULL;
		QCOMPARE(plugin.notices, QStringList({"closing C:\\Plugin\\inner.mpq", "closed C:\\Plugin\\inner.mpq",
			"closing C:\\Game\\StarDat.mpq", "closed C:\\Game\\StarDat.mpq"}));
		QVERIFY(!plugin.bToldUnderLock);
	}

	// ThunderGraft had to stop the music it read from an MPQ before the MPQ
	// closed, and so hooked Storm itself
	void aPluginIsToldBeforeAnMPQClosesWhileItIsStillOpen()
	{
		NoticePlugin plugin;
		g_plugins.pPlugins[0] = &plugin;
		g_plugins.nNumPlugins = 1;
		g_mpqs.bTellMPQChanges = TRUE;

		HANDLE hFirst, hSecond;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hFirst));
		QVERIFY(PatchOpenArchive("C:\\Game\\BrooDat.mpq", 2000, 0, &hSecond));
		plugin.notices.clear();
		plugin.stillOpen.clear();
		QVERIFY(PatchCloseArchive(hSecond));
		g_plugins.nNumPlugins = 0;
		g_plugins.pPlugins[0] = NULL;

		QCOMPARE(plugin.notices, QStringList({"closing C:\\Game\\BrooDat.mpq", "closed C:\\Game\\BrooDat.mpq"}));
		QCOMPARE(plugin.stillOpen, std::vector<bool>({true, false}));
		QVERIFY(!plugin.bToldUnderLock);
	}

	// They close with the game's last, after it, so they're told of after it, both times
	void thePatchMPQsAreToldOfClosingAfterTheGamesLast()
	{
		setPatchMPQs({"C:\\Mod\\low.mpq", "C:\\Mod\\high.mpq"});
		NoticePlugin plugin;
		g_plugins.pPlugins[0] = &plugin;
		g_plugins.nNumPlugins = 1;
		g_mpqs.bTellMPQChanges = TRUE;

		HANDLE hMPQ;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hMPQ));
		plugin.notices.clear();
		QVERIFY(PatchCloseArchive(hMPQ));
		g_plugins.nNumPlugins = 0;
		g_plugins.pPlugins[0] = NULL;

		QCOMPARE(plugin.notices, QStringList({
			"closing C:\\Game\\StarDat.mpq", "closing C:\\Mod\\high.mpq", "closing C:\\Mod\\low.mpq",
			"closed C:\\Game\\StarDat.mpq", "closed C:\\Mod\\high.mpq", "closed C:\\Mod\\low.mpq"}));
	}

	// So a plugin can tell which MPQ a file came from, with SFileGetFileArchive
	void aPluginIsGivenStormsHandleForAnMPQ()
	{
		NoticePlugin plugin;
		g_plugins.pPlugins[0] = &plugin;
		g_plugins.nNumPlugins = 1;
		g_mpqs.bTellMPQChanges = TRUE;

		HANDLE hMPQ;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hMPQ));
		g_plugins.nNumPlugins = 0;
		g_plugins.pPlugins[0] = NULL;
		QCOMPARE(plugin.handles, std::vector<HANDLE>({hMPQ}));

		MPQDRAFTMPQINFO2 info;
		DWORD nMPQs = 0;
		QVERIFY(Server2GetOpenMPQs(&g_plugins.PluginServers2[0].server, &info, sizeof(info), 1, &nMPQs));
		QCOMPARE(info.hMPQ, hMPQ);
	}

	// A plugin that opens an MPQ as it's told of another is told of it before
	// its call returns. The plugins after it are told of both in the order
	// they opened in, as are those before it.
	void anMPQOpenedInOnMPQChangeIsToldOfInOrder()
	{
		NoticePlugin before, after;
		OpeningPlugin opening;
		g_plugins.pPlugins[0] = &before;
		g_plugins.pPlugins[1] = &opening;
		g_plugins.pPlugins[2] = &after;
		g_plugins.nNumPlugins = 3;
		g_mpqs.bTellMPQChanges = TRUE;

		HANDLE hMPQ;
		QVERIFY(PatchOpenArchive("C:\\Game\\StarDat.mpq", 1000, 0, &hMPQ));
		g_plugins.nNumPlugins = 0;
		memset(g_plugins.pPlugins, 0, sizeof(g_plugins.pPlugins));

		QCOMPARE(opening.notices, QStringList({"opened C:\\Game\\StarDat.mpq", "opened C:\\Plugin\\other.mpq (inside)"}));
		QCOMPARE(before.notices, QStringList({"opened C:\\Game\\StarDat.mpq", "opened C:\\Plugin\\other.mpq"}));
		QCOMPARE(after.notices, QStringList({"opened C:\\Game\\StarDat.mpq", "opened C:\\Plugin\\other.mpq"}));
		QVERIFY(g_mpqs.pendingNotices.empty());
	}

	// --- Crashes -------------------------------------------------------------

	// The first thread to crash writes the report; a crash while it does, on
	// the same thread, doesn't try again
	void aCrashIsReportedOnce()
	{
		QVERIFY(BeginCrashReport());
		QVERIFY(!BeginCrashReport());
		EndCrashReport();
		QVERIFY(!BeginCrashReport());
	}

	// A thread that crashes while another is writing its report waits for it,
	// rather than ending the game before the report is written
	void aSecondCrashWaitsForTheFirstToBeReported()
	{
		QVERIFY(BeginCrashReport());
		HANDLE hDone = CreateEventA(NULL, TRUE, FALSE, NULL);
		BOOL bSecondReports = TRUE;
		std::thread second([&]() {
			bSecondReports = BeginCrashReport();
			SetEvent(hDone);
		});
		const bool bWaited = WaitForSingleObject(hDone, 500) == WAIT_TIMEOUT;
		EndCrashReport();
		const bool bReturned = WaitForSingleObject(hDone, 2000) == WAIT_OBJECT_0;
		second.join();
		CloseHandle(hDone);

		QVERIFY(bWaited);
		QVERIFY(bReturned);
		QVERIFY(!bSecondReports);
	}

	// --- Storm loaded late -----------------------------------------------------

	// Each LoadLibrary hook looks for Storm while it's still to be found. It
	// mustn't wait for g_csDataLock to do so: the thread holding it may be
	// waiting for the loader lock, which the hook's caller may hold, in a DllMain.
	void lookingForStormLoadedLateDoesNotWaitForTheDataLock_data()
	{
		QTest::addColumn<bool>("pending");
		QTest::newRow("Storm still to be found") << true;
		QTest::newRow("Storm found") << false;
	}

	void lookingForStormLoadedLateDoesNotWaitForTheDataLock()
	{
		QFETCH(bool, pending);
		g_storm.bStormPending = pending;

		HANDLE hHeld = CreateEventA(NULL, TRUE, FALSE, NULL);
		HANDLE hRelease = CreateEventA(NULL, TRUE, FALSE, NULL);
		HANDLE hDone = CreateEventA(NULL, TRUE, FALSE, NULL);
		std::thread holder([&]() {
			EnterCriticalSection(&g_csDataLock);
			SetEvent(hHeld);
			WaitForSingleObject(hRelease, INFINITE);
			LeaveCriticalSection(&g_csDataLock);
		});
		WaitForSingleObject(hHeld, INFINITE);
		std::thread looker([&]() {
			LocateLateStorm();
			SetEvent(hDone);
		});
		const bool bReturned = WaitForSingleObject(hDone, 2000) == WAIT_OBJECT_0;
		SetEvent(hRelease);
		holder.join();
		looker.join();
		CloseHandle(hHeld);
		CloseHandle(hRelease);
		CloseHandle(hDone);

		QVERIFY(bReturned);
		// This process has no Storm, so it's still to be found
		QCOMPARE((bool)g_storm.bStormPending, pending);
	}

	// --- The hooks plugins make ---------------------------------------------

	void eachHookCallsTheOneBeforeIt()
	{
		const HMODULE hHelper = LoadLibraryA(QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/helped/TestHelper.dll").toLocal8Bit().constData());
		QVERIFY(hHelper);
		const FARPROC pfnReal = GetProcAddress(hHelper, "TestHelperValue");
		QVERIFY(pfnReal);

		FARPROC lpFirstOriginal = NULL;
		FARPROC lpSecondOriginal = NULL;
		QVERIFY(Server2HookFunction(&g_plugins.PluginServers2[0].server, "TestHelper.dll", "TestHelperValue", FunctionCast<FARPROC>(hookA), &lpFirstOriginal));
		QCOMPARE((void*)lpFirstOriginal, (void*)pfnReal);
		QVERIFY(Server2HookFunction(&g_plugins.PluginServers2[1].server, "TestHelper.dll", "TestHelperValue", FunctionCast<FARPROC>(hookB), &lpSecondOriginal));
		QVERIFY(lpSecondOriginal == FunctionCast<FARPROC>(hookA));

		// Anything but the plugins gets the last hook, and a plugin the one below its own
		QCOMPARE((void*)FindPluginHook(hHelper, pfnReal, (void*)&eachHookCallsTheOneBeforeIt_caller), (void*)hookB);
		QCOMPARE((LONG)g_hooks.nHookedFunctions, (LONG)1);
		QVERIFY(g_hooks.nHookVersion >= 2);

		// A plugin hooks a function once, and a hook can only be on one function
		FARPROC lpOriginal = NULL;
		QVERIFY(!Server2HookFunction(&g_plugins.PluginServers2[0].server, "TestHelper.dll", "TestHelperValue", FunctionCast<FARPROC>(hookB), &lpOriginal));
		QCOMPARE(GetLastError(), (DWORD)ERROR_ALREADY_EXISTS);
		QVERIFY(!Server2HookFunction(&g_plugins.PluginServers2[2].server, "kernel32.dll", "GetTickCount", FunctionCast<FARPROC>(hookA), &lpOriginal));
		QCOMPARE(GetLastError(), (DWORD)ERROR_INVALID_PARAMETER);
	}

	// MPQDraft answers GetProcAddress for the hooks by who calls it, which a
	// plugin's hook on it would hide, so plugins hook the functions themselves
	void aHookOnGetProcAddressIsRefused()
	{
		FARPROC lpOriginal = NULL;
		QVERIFY(!Server2HookFunction(&g_plugins.PluginServers2[0].server, "kernel32.dll", "GetProcAddress", FunctionCast<FARPROC>(hookA), &lpOriginal));
		QCOMPARE(GetLastError(), (DWORD)ERROR_NOT_SUPPORTED);
		QVERIFY(!lpOriginal);
		if (GetModuleHandleA("KernelBase.dll") && GetProcAddress(GetModuleHandleA("KernelBase.dll"), "GetProcAddress"))
		{
			QVERIFY(!Server2HookFunction(&g_plugins.PluginServers2[0].server, "KernelBase.dll", "GetProcAddress", FunctionCast<FARPROC>(hookA), &lpOriginal));
			QCOMPARE(GetLastError(), (DWORD)ERROR_NOT_SUPPORTED);
		}
		QCOMPARE((LONG)g_hooks.nHookedFunctions, (LONG)0);
	}

	void aHookOnAFunctionThatIsNotThereIsRefused()
	{
		FARPROC lpOriginal = NULL;
		QVERIFY(!Server2HookFunction(&g_plugins.PluginServers2[0].server, "NotLoaded.dll", "Function", FunctionCast<FARPROC>(hookA), &lpOriginal));
		QCOMPARE(GetLastError(), (DWORD)ERROR_MOD_NOT_FOUND);
		QVERIFY(!Server2HookFunction(&g_plugins.PluginServers2[0].server, "kernel32.dll", "NoSuchFunction", FunctionCast<FARPROC>(hookA), &lpOriginal));
		QCOMPARE(GetLastError(), (DWORD)ERROR_PROC_NOT_FOUND);
		// Only a plugin's own server can hook
		MPQDRAFTSERVER2 other = {};
		QVERIFY(!Server2HookFunction(&other, "kernel32.dll", "GetTickCount", FunctionCast<FARPROC>(hookA), &lpOriginal));
		QCOMPARE(GetLastError(), (DWORD)ERROR_INVALID_PARAMETER);
		QCOMPARE((LONG)g_hooks.nHookedFunctions, (LONG)0);
	}

	// --- What's reported to whoever started the game ------------------------

	void ourOwnErrorsHaveNoPluginsName()
	{
		const std::string file = inTemp("reports.txt");
		SetLastError(ERROR_FILE_NOT_FOUND);
		ReportOwnError(file.c_str(), "An MPQ could not be loaded.");
		// It's kept, for whoever reports the error next
		QCOMPARE(GetLastError(), (DWORD)ERROR_FILE_NOT_FOUND);

		const std::vector<GameReport> reports = readGameReports(file);
		QCOMPARE((int)reports.size(), 1);
		QCOMPARE(reports[0].severity, (unsigned int)MPQDRAFT_REPORT_ERROR);
		QCOMPARE(reports[0].plugin, std::string());
		QCOMPARE(reports[0].message, std::string("An MPQ could not be loaded."));
		QCOMPARE(describeOwnErrors(reports), std::string("An MPQ could not be loaded."));
	}

	void aPluginsReportsGoUnderItsName()
	{
		const std::string file = inTemp("reports.txt");
		strcpy(g_patch.szReportFile, file.c_str());
		g_plugins.pluginTexts.resize(2);
		g_plugins.pluginTexts[1].name = "Second plugin";
		Server2Report(&g_plugins.PluginServers2[1].server, MPQDRAFT_REPORT_WARNING, "Careful");
		WriteGameNote(GAME_NOTE_PATCHED);

		const std::vector<GameReport> reports = readGameReports(file);
		QCOMPARE((int)reports.size(), 1);
		QCOMPARE(reports[0].plugin, std::string("Second plugin"));
		QCOMPARE(reports[0].severity, (unsigned int)MPQDRAFT_REPORT_WARNING);
		// A warning isn't a failure
		QCOMPARE(judgeGameReports(readGameReportFile(file)), GAME_PATCHED);
	}

	// Without a file, nothing is written anywhere
	void nothingIsWrittenWithoutAFile()
	{
		g_plugins.pluginTexts.resize(1);
		Server2Report(&g_plugins.PluginServers2[0].server, MPQDRAFT_REPORT_ERROR, "Lost");
		WriteGameNote(GAME_NOTE_PATCHED);
		QCOMPARE(QDir(tempDir->path()).entryList(QDir::Files), QStringList());
	}

public:
	static void eachHookCallsTheOneBeforeIt_caller() {}
};

QTEST_GUILESS_MAIN(GameSideTests)
#include "tst_gameside.moc"
