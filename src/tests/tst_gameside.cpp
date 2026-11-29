/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Tests of the patcher DLL's game side without a game: the list of open MPQs,
// the chains of hooks plugins make, and the reports, called directly, with a
// fake Storm in g_storm. KernelTests runs the same code in a dummy game.

#include "dll/GameState.h"
#include <QtTest>
#include <QDir>
#include <QTemporaryDir>
#include <map>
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
		g_plugins.nNumPlugins = 0;
		g_plugins.pluginTexts.clear();
		memset((void*)&g_hooks, 0, sizeof(g_hooks));
		g_storm.SFileOpenArchive = FakeOpenArchive;
		g_storm.SFileCloseArchive = FakeCloseArchive;
		openArchives.clear();
		openedNames.clear();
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

	// --- The hooks plugins make ---------------------------------------------

	void eachHookCallsTheOneBeforeIt()
	{
		const HMODULE hHelper = LoadLibraryA(QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/helped/TestHelper.dll").toLocal8Bit().constData());
		QVERIFY(hHelper);
		const FARPROC pfnReal = GetProcAddress(hHelper, "TestHelperValue");
		QVERIFY(pfnReal);

		void* lpFirstOriginal = NULL;
		void* lpSecondOriginal = NULL;
		QVERIFY(Server2HookFunction(&g_plugins.PluginServers2[0].server, "TestHelper.dll", "TestHelperValue", (void*)hookA, &lpFirstOriginal));
		QCOMPARE((void*)lpFirstOriginal, (void*)pfnReal);
		QVERIFY(Server2HookFunction(&g_plugins.PluginServers2[1].server, "TestHelper.dll", "TestHelperValue", (void*)hookB, &lpSecondOriginal));
		QCOMPARE(lpSecondOriginal, (void*)hookA);

		// Anything but the plugins gets the last hook, and a plugin the one below its own
		QCOMPARE((void*)FindPluginHook(hHelper, pfnReal, (void*)&eachHookCallsTheOneBeforeIt_caller), (void*)hookB);
		QCOMPARE((LONG)g_hooks.nHookedFunctions, (LONG)1);
		QVERIFY(g_hooks.nHookVersion >= 2);

		// A plugin hooks a function once, and a hook can only be on one function
		void* lpOriginal = NULL;
		QVERIFY(!Server2HookFunction(&g_plugins.PluginServers2[0].server, "TestHelper.dll", "TestHelperValue", (void*)hookB, &lpOriginal));
		QCOMPARE(GetLastError(), (DWORD)ERROR_ALREADY_EXISTS);
		QVERIFY(!Server2HookFunction(&g_plugins.PluginServers2[2].server, "kernel32.dll", "GetTickCount", (void*)hookA, &lpOriginal));
		QCOMPARE(GetLastError(), (DWORD)ERROR_INVALID_PARAMETER);
	}

	void aHookOnAFunctionThatIsNotThereIsRefused()
	{
		void* lpOriginal = NULL;
		QVERIFY(!Server2HookFunction(&g_plugins.PluginServers2[0].server, "NotLoaded.dll", "Function", (void*)hookA, &lpOriginal));
		QCOMPARE(GetLastError(), (DWORD)ERROR_MOD_NOT_FOUND);
		QVERIFY(!Server2HookFunction(&g_plugins.PluginServers2[0].server, "kernel32.dll", "NoSuchFunction", (void*)hookA, &lpOriginal));
		QCOMPARE(GetLastError(), (DWORD)ERROR_PROC_NOT_FOUND);
		// Only a plugin's own server can hook
		MPQDRAFTSERVER2 other = {};
		QVERIFY(!Server2HookFunction(&other, "kernel32.dll", "GetTickCount", (void*)hookA, &lpOriginal));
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
