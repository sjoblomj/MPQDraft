/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_kernel.cpp : Runs a dummy game with a fake Storm through the real patcher,
// so the code that runs inside the game's process gets tested too. See
// kernel/dummygame.cpp for the commands the game understands.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <tlhelp32.h>
// Before Qt's headers, as Qt's qresource.h uses the same include guard
#include "common/QResource.h"
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QTemporaryDir>
#include <QRegularExpression>
#include <QTextStream>
#include <QThread>
#include <QElapsedTimer>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>
#include "core/PatcherApi.h"
#include "core/PatcherFlags.h"
#include "core/PluginSettings.h"
#include "core/GameReports.h"
#include "sempq/SEMPQCreator.h"
#include "tests/testbinaries.h"

static const int DEFAULT_TIMEOUT_MS = 30000;

struct GameRun
{
	bool bHung = false;		// The game had to be killed, most likely because of an error dialog
	bool bFinished = false;	// The game got to the end of its commands
	BOOL bPatcherResult = FALSE;
	DWORD dwPatcherError = 0;	// GetLastError, if the patcher failed
	// With startThenWait: whether the game was started, the thread that was asked on, and whether the game had got to the end of its commands by then
	BOOL bStarted = FALSE;
	DWORD dwStartThread = 0;
	bool bFinishedWhenStarted = false;
	// With runGameCollecting: what was reported, by the plugins and the patcher itself
	std::vector<GameReport> reports;
	QMultiMap<QString, QString> report;

	QString value(const QString& key) const { return report.value(key, "(not reported)"); }
};

// The dummy games running now that this test program started, itself or through
// the SEMPQs it ran. Only those, so that another test program running at the
// same time, such as one from another build, keeps its own.
static std::vector<DWORD> findDummyGames()
{
	std::vector<DWORD> games;
	HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (hSnapshot == INVALID_HANDLE_VALUE)
		return games;

	std::vector<PROCESSENTRY32W> processes;
	PROCESSENTRY32W entry;
	entry.dwSize = sizeof(entry);
	for (BOOL bMore = Process32FirstW(hSnapshot, &entry); bMore; bMore = Process32NextW(hSnapshot, &entry))
		processes.push_back(entry);
	CloseHandle(hSnapshot);

	// This program's descendants, found a generation at a time
	std::vector<DWORD> descendants = {GetCurrentProcessId()};
	for (size_t nKnown = 0; nKnown != descendants.size();)
	{
		nKnown = descendants.size();
		for (const PROCESSENTRY32W& process : processes)
		{
			const bool bChild = std::find(descendants.begin(), descendants.end(), process.th32ParentProcessID) != descendants.end();
			const bool bKnown = std::find(descendants.begin(), descendants.end(), process.th32ProcessID) != descendants.end();
			if (bChild && !bKnown)
				descendants.push_back(process.th32ProcessID);
		}
	}

	for (const PROCESSENTRY32W& process : processes)
	{
		const QString exeFile = QString::fromWCharArray(process.szExeFile);
		if (exeFile.compare("DummyGame.exe", Qt::CaseInsensitive) != 0 && exeFile.compare("StarCraft.exe", Qt::CaseInsensitive) != 0)
			continue;
		if (std::find(descendants.begin() + 1, descendants.end(), process.th32ProcessID) == descendants.end())
			continue;

		games.push_back(process.th32ProcessID);
	}
	return games;
}

// Ends the dummy games this test program started. The patcher only returns
// once the game has ended.
static void killDummyGames()
{
	for (DWORD dwProcessID : findDummyGames())
	{
		HANDLE hProcess = OpenProcess(PROCESS_TERMINATE, FALSE, dwProcessID);
		if (hProcess)
		{
			TerminateProcess(hProcess, 1);
			CloseHandle(hProcess);
		}
	}
}

// What a debugger saw of a game
struct DebugSession
{
	bool bAttached = false;
	bool bExited = false;			// The game ended while it was being debugged
	int nPatcherBreaks = 0;			// Breakpoints the game ran into in the patcher DLL. The one a debugger causes by attaching is elsewhere.
};

// The file name of the module an address is in, in another process, or an
// empty string if it's in none
static QString moduleAt(DWORD dwProcessID, const void* lpAddress)
{
	QString name;
	HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, dwProcessID);
	if (hSnapshot == INVALID_HANDLE_VALUE)
		return name;

	MODULEENTRY32W entry;
	entry.dwSize = sizeof(entry);
	for (BOOL bMore = Module32FirstW(hSnapshot, &entry); bMore; bMore = Module32NextW(hSnapshot, &entry))
	{
		if ((const BYTE*)lpAddress >= entry.modBaseAddr && (const BYTE*)lpAddress < entry.modBaseAddr + entry.modBaseSize)
			name = QString::fromWCharArray(entry.szModule);
	}
	CloseHandle(hSnapshot);
	return name;
}

// Attaches to a game as a debugger does, and lets it run on from everything it
// stops at, until it ends. The game is left running if it takes too long.
static DebugSession debugUntilExit(DWORD dwProcessID, int timeoutMs)
{
	DebugSession session;
	if (!DebugActiveProcess(dwProcessID))
		return session;
	session.bAttached = true;
	DebugSetProcessKillOnExit(FALSE);

	QElapsedTimer timer;
	timer.start();
	while (!session.bExited && timer.elapsed() < timeoutMs)
	{
		DEBUG_EVENT event;
		if (!WaitForDebugEvent(&event, 250))
			continue;

		DWORD dwContinue = DBG_CONTINUE;
		switch (event.dwDebugEventCode)
		{
		case CREATE_PROCESS_DEBUG_EVENT:
			if (event.u.CreateProcessInfo.hFile)
				CloseHandle(event.u.CreateProcessInfo.hFile);
			break;
		case LOAD_DLL_DEBUG_EVENT:
			if (event.u.LoadDll.hFile)
				CloseHandle(event.u.LoadDll.hFile);
			break;
		case EXCEPTION_DEBUG_EVENT:
			if (event.u.Exception.ExceptionRecord.ExceptionCode != EXCEPTION_BREAKPOINT)
				dwContinue = DBG_EXCEPTION_NOT_HANDLED;
			else if (moduleAt(dwProcessID, event.u.Exception.ExceptionRecord.ExceptionAddress).compare("MPQDraftDLL.dll", Qt::CaseInsensitive) == 0)
				session.nPatcherBreaks++;
			break;
		case EXIT_PROCESS_DEBUG_EVENT:
			session.bExited = true;
			break;
		}
		ContinueDebugEvent(event.dwProcessId, event.dwThreadId, dwContinue);
	}

	if (!session.bExited)
		DebugActiveProcessStop(dwProcessID);
	return session;
}


// The Windows display language, as plugins are told it when MPQDraft's own isn't
// known, such as "en-US"
static QString windowsLanguage()
{
	char szLanguage[16] = "", szCountry[16] = "";
	const LCID lcid = MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT);
	if (!GetLocaleInfoA(lcid, LOCALE_SISO639LANGNAME, szLanguage, sizeof(szLanguage)))
		return "en";
	if (!GetLocaleInfoA(lcid, LOCALE_SISO3166CTRYNAME, szCountry, sizeof(szCountry)))
		return szLanguage;
	return QString("%1-%2").arg(szLanguage, szCountry);
}

// Gives this process, and the programs it starts, a temporary folder of their own while it exists
class OwnTemporaryFolder
{
public:
	explicit OwnTemporaryFolder(const QString& path) : path(path), oldTmp(qgetenv("TMP")), oldTemp(qgetenv("TEMP"))
	{
		if (!QDir().mkpath(path))
			qFatal("Could not make a temporary folder");
		qputenv("TMP", path.toLocal8Bit());
		qputenv("TEMP", path.toLocal8Bit());
	}
	~OwnTemporaryFolder()
	{
		qputenv("TMP", oldTmp);
		qputenv("TEMP", oldTemp);
	}
	QStringList contents() const
	{
		return QDir(path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
	}
private:
	const QString path;
	const QByteArray oldTmp, oldTemp;
};

class KernelTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;
	HMODULE hPatcherDLL = NULL;
	// If set, runGame runs a copy of the dummy game by this name, such as
	// StarCraft.exe, from a folder in tempDir. Only DummyGame.exe and
	// StarCraft.exe can be ended if they hang.
	QString gameName;
	// Modules runGame adds for the first plugin, by module ID
	QList<QPair<DWORD, QString>> firstPluginModules;
	// If set, runGame starts a copy of the dummy game by this name instead,
	// beside the game, which then starts the game, as a launcher does. Needs
	// gameName, which is then the only program the patch is for.
	QString launcherName;
	// How many times the game is passed over before it's patched, as for Diablo
	DWORD shuntCount = 0;
	// What runGame's request has besides: the language, the host and the
	// report file, if they're set
	std::string language, reportFile;
	const MPQDRAFTHOST2* host = NULL;
	// If set, runGame calls this on the test's thread once the patcher has been
	// started, before waiting for the game to end
	std::function<void()> whileGameRuns;
	// If set, the launcher doesn't start the game, as when the user closes it instead
	bool launcherSkipsGame = false;
	// If set, runGame starts this program instead of a dummy game, and it's also the one to patch
	QString programOverride;
	// If set, runGame starts the game with MPQDraftPatchStart and then waits
	// for it with MPQDraftPatchWait, as the patch wizard does, rather than
	// with MPQDraftPatch, which does both
	bool startThenWait = false;
	// Changes what a SEMPQ is made with in runSEMPQ
	std::function<void(SEMPQCreationParams&)> adjustSEMPQ;

	static QString nativePath(const QString& path)
	{
		return QDir::toNativeSeparators(path);
	}

	static QString besideTests(const QString& relativePath)
	{
		return nativePath(QCoreApplication::applicationDirPath() + "/" + relativePath);
	}

	QString inTemp(const QString& name) const
	{
		return nativePath(tempDir->path() + "/" + name);
	}

	// Creates an "MPQ" for the fake Storm, and returns its path
	QString writeArchive(const QString& name, const QMap<QString, QString>& files) const
	{
		QFile file(inTemp(name));
		if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
			qFatal("Could not create a test archive");

		QTextStream stream(&file);
		for (auto it = files.begin(); it != files.end(); ++it)
			stream << it.key() << "=" << it.value() << "\n";
		return inTemp(name);
	}

	// The game's own archive
	QString writeBaseArchive() const
	{
		return writeArchive("base.mpq", {{"patch.txt", "from-base"}, {"only-base.txt", "base-only"}});
	}

	QMultiMap<QString, QString> readReport() const
	{
		QMultiMap<QString, QString> report;
		QFile file(inTemp("report.txt"));
		if (file.open(QIODevice::ReadOnly | QIODevice::Text))
		{
			while (!file.atEnd())
			{
				const QString line = QString::fromLocal8Bit(file.readLine()).trimmed();
				const int separator = line.indexOf('=');
				if (separator >= 0)
					report.insert(line.left(separator), line.mid(separator + 1));
			}
		}
		return report;
	}

	// Runs the game through the real patcher, from one of the folders with a Storm variant.
	// The call is on a separate thread, as it doesn't return while the game is still running.
	GameRun runGame(const QString& stormVariant, const QStringList& commands, const QStringList& mpqs = {},
		const QStringList& plugins = {}, DWORD dwFlags = 0, int timeoutMs = DEFAULT_TIMEOUT_MS)
	{
		MPQDraftPatchPtr patcher = (MPQDraftPatchPtr)GetProcAddress(hPatcherDLL, "MPQDraftPatch");
		if (!patcher)
			qFatal("MPQDraftPatch not found");

		std::string target = besideTests("kernel/" + stormVariant + "/DummyGame.exe").toStdString();
		if (!gameName.isEmpty())
		{
			QDir().mkpath(inTemp("game"));
			if (!QFile::copy(besideTests("kernel/" + stormVariant + "/DummyGame.exe"), inTemp("game/" + gameName))
				|| !QFile::copy(besideTests("kernel/" + stormVariant + "/Storm.dll"), inTemp("game/Storm.dll"))
				|| !QFile::copy(besideTests("kernel/" + stormVariant + "/ExitCloser.dll"), inTemp("game/ExitCloser.dll")))
				qFatal("Could not copy the dummy game");
			target = inTemp("game/" + gameName).toStdString();
		}
		const std::string directory = nativePath(tempDir->path()).toStdString();

		std::string program = target;
		QStringList allCommands = commands;
		if (!launcherName.isEmpty())
		{
			if (gameName.isEmpty() || !QFile::copy(besideTests("kernel/" + stormVariant + "/DummyGame.exe"), inTemp("game/" + launcherName)))
				qFatal("Could not copy the dummy game as a launcher");
			program = inTemp("game/" + launcherName).toStdString();
			if (!launcherSkipsGame)
				allCommands.prepend("spawnexe:" + QString::fromStdString(target));
		}
		if (!programOverride.isEmpty())
			program = target = programOverride.toStdString();

		std::string parameters;
		for (const QString& command : allCommands)
			parameters += (parameters.empty() ? "\"" : " \"") + command.toStdString() + "\"";

		std::vector<std::string> mpqStorage;
		for (const QString& mpq : mpqs)
			mpqStorage.push_back(mpq.toStdString());
		std::vector<LPCSTR> mpqPointers;
		for (const std::string& mpq : mpqStorage)
			mpqPointers.push_back(mpq.c_str());

		// Each plugin gets its own component number, as MPQDraft gives them
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		for (const QString& plugin : plugins)
		{
			MPQDRAFTPLUGINMODULE module = {};
			module.dwComponentID = 0x51440001 + (DWORD)modules.size();
			module.bExecute = TRUE;
			strncpy(module.szModuleFileName, plugin.toLocal8Bit().constData(), sizeof(module.szModuleFileName) - 1);
			modules.push_back(module);
		}
		for (const auto& extra : firstPluginModules)
		{
			MPQDRAFTPLUGINMODULE module = {};
			module.dwComponentID = 0x51440001;
			module.dwModuleID = extra.first;
			strncpy(module.szModuleFileName, extra.second.toLocal8Bit().constData(), sizeof(module.szModuleFileName) - 1);
			modules.push_back(module);
		}

		qputenv("MPQDRAFT_TEST_REPORT", inTemp("report.txt").toLocal8Bit());

		MPQDRAFTPATCHREQUEST request = {};
		request.cbSize = sizeof(request);
		request.lpszProgramPath = program.c_str();
		request.lpszParameters = parameters.c_str();
		request.lpszStartFolder = directory.c_str();
		request.lpszTargetPath = target.c_str();
		request.dwFlags = dwFlags;
		request.nShuntCount = shuntCount;
		request.nMPQs = (DWORD)mpqPointers.size();
		request.lplpszMPQs = mpqPointers.empty() ? NULL : mpqPointers.data();
		request.nModules = (DWORD)modules.size();
		request.lpModules = modules.empty() ? NULL : modules.data();
		request.lpszLanguage = language.empty() ? NULL : language.c_str();
		request.lpszReportFile = reportFile.empty() ? NULL : reportFile.c_str();
		request.lpHost = host;

		GameRun run;
		QScopedPointer<QThread> thread(QThread::create([&]() {
			if (startThenWait)
			{
				MPQDraftPatchStartPtr start = (MPQDraftPatchStartPtr)GetProcAddress(hPatcherDLL, "MPQDraftPatchStart");
				MPQDraftPatchWaitPtr wait = (MPQDraftPatchWaitPtr)GetProcAddress(hPatcherDLL, "MPQDraftPatchWait");
				if (!start || !wait)
				{
					run.dwPatcherError = ERROR_PROC_NOT_FOUND;
					return;
				}

				run.dwStartThread = GetCurrentThreadId();
				MPQDRAFTPATCHSESSION* lpSession = start(&request);
				run.bStarted = lpSession != NULL;
				run.dwPatcherError = run.bStarted ? 0 : GetLastError();
				run.bFinishedWhenStarted = readReport().contains("finished");
				if (run.bStarted)
				{
					// Waiting calls no plugin, so it can be left to another thread
					QScopedPointer<QThread> waiter(QThread::create([&]() { run.bPatcherResult = wait(lpSession); }));
					waiter->start();
					waiter->wait();
				}
				return;
			}

			run.bPatcherResult = patcher(&request);
			run.dwPatcherError = run.bPatcherResult ? 0 : GetLastError();
		}));
		thread->start();
		if (whileGameRuns)
			whileGameRuns();

		if (!thread->wait(timeoutMs))
		{
			run.bHung = true;
			killDummyGames();
			thread->wait();
		}

		run.report = readReport();
		run.bFinished = run.report.contains("finished");
		return run;
	}

	// Waits for the dummy game to be running, and returns its process ID, or 0 if it isn't after a while
	static DWORD waitForDummyGame()
	{
		QElapsedTimer timer;
		timer.start();
		while (timer.elapsed() < 10000)
		{
			const std::vector<DWORD> games = findDummyGames();
			if (!games.empty())
				return games.front();
			QTest::qSleep(50);
		}
		return 0;
	}

private slots:
	void initTestCase()
	{
		hPatcherDLL = LoadLibraryA(besideTests("MPQDraftDLL.dll").toLocal8Bit().constData());
		QVERIFY2(hPatcherDLL, "Could not load the patcher DLL");
		// The SEMPQ creator keeps a list of temporary files, as MPQDraft does
		QResourceInitialize();
	}

	void cleanupTestCase()
	{
		DeleteTemporaryFiles();
		QResourceDestroy();
	}

	void init()
	{
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
	}

	void cleanup()
	{
		tempDir.reset();
		gameName.clear();
		firstPluginModules.clear();
		launcherName.clear();
		shuntCount = 0;
		whileGameRuns = nullptr;
		launcherSkipsGame = false;
		programOverride.clear();
		startThenWait = false;
		adjustSEMPQ = nullptr;
		deleteTestRegistryKeys();
		qunsetenv("MPQDRAFT_TEST_ABORT");
		qunsetenv("MPQDRAFT_TEST_STORM_REFUSES_FLAGS");
		qunsetenv("MPQDRAFT_TEST_ON_EXIT");
		qunsetenv("MPQDRAFT_TEST_INIT_READ");
		qunsetenv("MPQDRAFT_TEST_INIT_ARCHIVE");
		qunsetenv("MPQDRAFT_TEST_EXIT_ARCHIVE");
		qunsetenv("MPQDRAFT_TEST_OPEN_MPQS");
		qunsetenv("MPQDRAFT_TEST_MPQ_CHANGES");
		qunsetenv("MPQDRAFT_TEST_WINDOW");
		qunsetenv("MPQDRAFT_TEST_INIT_WINDOW");
		qunsetenv("MPQDRAFT_TEST_REPORTS");
		qunsetenv("MPQDRAFT_TEST_CRASH");
		qunsetenv("MPQDRAFT_TEST_HOOK");
		qunsetenv("MPQDRAFT_TEST_HOOK_RENAME");
		qunsetenv("MPQDRAFT_TEST_INTERFACE");
		qunsetenv("MPQDRAFT_TEST_INTERFACE_FROM");
		qunsetenv("MPQDRAFT_TEST_INTERFACE_VERSION");
		qunsetenv("MPQDRAFT_TEST_CRASH_ONLY");
		qunsetenv("MPQDRAFT_TEST_PREPARE");
		qunsetenv("MPQDRAFT_TEST_PREPARE_FILE");
		qunsetenv("MPQDRAFT_TEST_CANT_PATCH");
		qunsetenv("MPQDRAFT_TEST_NO_MESSAGE");
		host = NULL;
		language.clear();
		reportFile.clear();
	}

	// What the next games' requests have
	void setLanguage(LPCSTR lpszLanguage)
	{
		language = lpszLanguage ? lpszLanguage : "";
	}

	void setHost(const MPQDRAFTHOST2* lpHost)
	{
		host = lpHost;
	}

	void setReportFile(LPCSTR lpszReportFile)
	{
		reportFile = lpszReportFile ? lpszReportFile : "";
	}

	// Has the next games' reports collected in a new temporary file, as the
	// launcher does, and returns its path for finishCollecting
	std::string startCollecting()
	{
		reportFile = createGameReportFile();
		return reportFile;
	}

	// The reports, once the game has ended. The file is deleted, and the next
	// games' reports aren't collected.
	std::vector<GameReport> finishCollecting(const std::string& file)
	{
		reportFile.clear();
		return takeGameReports(file);
	}

	// As the GUI does, with the language it's shown in
	void newStylePluginsInTheGameAreToldTheLanguageGiven()
	{
		setLanguage("ko");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("host.language"), QString("ko"));
	}

	// Plugins' names are in that language too, where they have them: those plugins are told of each other, and those their reports go under
	void pluginsInTheGameAreNamedInTheLanguageGiven()
	{
		const std::string reportFile = startCollecting();
		setLanguage("sv");
		qputenv("MPQDRAFT_TEST_REPORTS", "1");
		qputenv("MPQDRAFT_TEST_PREPARE", "warn");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll"), besideTests("TestPlugin.dll")});
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("game.plugins"), QString("org.mpqdraft.test2:Testinsticksprogram 2:2.0|::"));
		QCOMPARE(run.value("launch.plugins"), QString("org.mpqdraft.test2:Testinsticksprogram 2:2.0|::"));
		QVERIFY(!reports.empty());
		// The first is from before the game started, and the rest from inside it
		QCOMPARE(reports.front().plugin, std::string("Testinsticksprogram 2"));
		QCOMPARE(reports.back().plugin, std::string("Testinsticksprogram 2"));
	}

	void pluginsInTheGameAreNamedAsWrittenInALanguageTheyHaveNotGot()
	{
		setLanguage("ko");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("game.plugins"), QString("org.mpqdraft.test2:Test plugin 2:2.0"));
	}

	// As the CLI and SEMPQs do
	void withoutALanguageGivenPluginsInTheGameAreToldWindows()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("host.language"), windowsLanguage());
	}

	// --- Which process plugins are in -----------------------------------------

	void aPluginInTheProcessMPQDraftStartedIsToldSo()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("game.depth"), QString("0"));
		QCOMPARE(run.value("game.earlier"), QString("0"));
		QCOMPARE(run.value("game.parent"), QString(""));
	}

	// Plugins are loaded again in each process that runs the game
	void aPluginInAGameThatRestartedItselfIsToldSo()
	{
		const GameRun run = runGame("full", {"spawn", "open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("spawn"), QString("1"));
		// The latest first
		QCOMPARE(run.report.values("game.depth"), QStringList({"1", "0"}));
		QCOMPARE(run.report.values("game.earlier"), QStringList({"1", "0"}));
		QCOMPARE(run.report.values("game.parent"), QStringList({"DummyGame.exe", ""}));
	}

	// The game isn't patched again when it starts itself, however it finds CreateProcessA
	void withNoSpawningAGameStartedThroughGetProcAddressIsNotPatched()
	{
		const GameRun run = runGame("full", {"spawnvia", "open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")}, MPQD_NO_SPAWNING);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("spawnvia"), QString("1"));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	void aPluginInAGameThatRestartedItselfTwiceIsToldSo()
	{
		const GameRun run = runGame("full", {"spawn", "spawn", "open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.values("game.depth"), QStringList({"2", "1", "0"}));
		QCOMPARE(run.report.values("game.earlier"), QStringList({"2", "1", "0"}));
	}

	// The launcher isn't the game, so plugins aren't loaded in it
	void aPluginInAGameStartedByALauncherIsToldSo()
	{
		gameName = "StarCraft.exe";
		launcherName = "DummyGame.exe";
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("spawnexe"), QString("1"));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QCOMPARE(run.value("game.target"), QString("StarCraft.exe"));
		QCOMPARE(run.value("game.depth"), QString("1"));
		QCOMPARE(run.value("game.earlier"), QString("0"));
		QCOMPARE(run.value("game.parent"), QString("DummyGame.exe"));
	}

	// As Diablo, whose first process only starts the game again
	void aPluginInAGameThatWasPassedOverFirstIsToldItIsTheFirst()
	{
		shuntCount = 1;
		const GameRun run = runGame("full", {"spawn", "open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QCOMPARE(run.value("game.depth"), QString("1"));
		QCOMPARE(run.value("game.earlier"), QString("0"));
		QCOMPARE(run.value("game.parent"), QString("DummyGame.exe"));
	}

	// The shunt count is how often the game's own program starts again before
	// it's patched. A launcher used to take one off it too, so the game was
	// patched as soon as the launcher started it, and again when it started
	// itself again.
	void aLauncherDoesntUseUpTheShuntCount()
	{
		shuntCount = 1;
		gameName = "StarCraft.exe";
		launcherName = "DummyGame.exe";
		const GameRun run = runGame("full", {"spawn", "open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QCOMPARE(run.value("game.depth"), QString("2"));
		QCOMPARE(run.value("game.earlier"), QString("0"));
		QCOMPARE(run.value("game.parent"), QString("StarCraft.exe"));
	}

	// A program the game starts, which isn't the game, such as a helper that
	// runs on after it, used to keep MPQDraft waiting until it ended
	void aProgramTheGameStartsDoesntKeepMPQDraftWaiting()
	{
		QDir().mkpath(inTemp("helper"));
		for (const char* lpszFile : {"Storm.dll", "ExitCloser.dll"})
			QVERIFY(QFile::copy(besideTests(QString("kernel/full/") + lpszFile), inTemp(QString("helper/") + lpszFile)));
		QVERIFY(QFile::copy(besideTests("kernel/full/DummyGame.exe"), inTemp("helper/Helper.exe")));

		QElapsedTimer timer;
		timer.start();
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "startexe:" + inTemp("helper/Helper.exe"), "sleep:6000"}, {}, {besideTests("TestPlugin2.dll")});
		const qint64 elapsed = timer.elapsed();
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("startexe"), QString("1"));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QVERIFY2(elapsed < 4500, qPrintable(QString::number(elapsed)));

		// The helper ends on its own, after the game
		QTRY_COMPARE_WITH_TIMEOUT(readReport().count("finished"), 2, 10000);
	}

	// A launcher, though, is waited for, as it hasn't started the game yet
	void aLauncherKeepsMPQDraftWaiting()
	{
		gameName = "StarCraft.exe";
		launcherName = "DummyGame.exe";
		launcherSkipsGame = true;
		QElapsedTimer timer;
		timer.start();
		const GameRun run = runGame("full", {"sleep:3000"}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QVERIFY2(timer.elapsed() >= 3000, qPrintable(QString::number(timer.elapsed())));
	}

	// --- Before the game starts -----------------------------------------------

	void aPluginPreparesTheGameInTheProcessThatStartsIt()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.values("launch.pid"), QStringList({QString::number(GetCurrentProcessId())}));
		QCOMPARE(run.value("launch.where"), QString("setup"));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	void aPluginPreparingTheGameIsToldWhatItIsStartedWith()
	{
		QFile values(inTemp("values.txt"));
		QVERIFY(values.open(QIODevice::WriteOnly));
		values.write("player=Zeratul\nfast=1\nquality=low\n");
		values.close();
		QFile modFile(inTemp("mod-setting.dat"));
		QVERIFY(modFile.open(QIODevice::WriteOnly));
		modFile.write("the mod");
		modFile.close();
		firstPluginModules = {{SETTINGS_VALUES_MODULE_ID, inTemp("values.txt")}, {settingFileModuleID(0), inTemp("mod-setting.dat")}};
		gameName = "StarCraft.exe";
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const QString other = writeArchive("other.mpq", {{"patch.txt", "from-other"}});

		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {mod, other},
			{besideTests("TestPlugin2.dll"), besideTests("TestPlugin.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("launch.game"), QString("starcraft"));
		QCOMPARE(run.value("launch.target"), QString("StarCraft.exe"));
		QCOMPARE(run.value("launch.version"), QString("1.16.1.1"));
		QCOMPARE(run.value("launch.mpqs"), QString("mod.mpq|other.mpq"));
		QCOMPARE(run.value("launch.plugins"), QString("org.mpqdraft.test2:Test plugin 2:2.0|::"));
		QCOMPARE(run.value("launch.settings"), QString("mod_file=the mod|player=Zeratul|fast=1|quality=low"));
		QCOMPARE(run.value("launch.ownmodule.file"), QString("TestPlugin2.dll"));
	}

	void aPluginPreparingTheGameIsToldTheLanguageGiven()
	{
		setLanguage("ko");
		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("launch.language"), QString("ko"));
	}

	// MPQDraft has the plugin loaded already, and gives the patcher the host the plugin got then
	void aPluginPreparingTheGameGetsTheHostMPQDraftShares()
	{
		MPQDRAFTHOST2 host = {sizeof(MPQDRAFTHOST2), 20261201, MPQDRAFT_HOST_SETUP, "sv"};
		setHost(&host);
		setLanguage("ko");
		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("launch.language"), QString("sv"));
		QVERIFY(run.report.values("host.version").contains("20261201"));
		// The game is another process
		QCOMPARE(run.value("host.language"), QString("ko"));
	}

	void whatAPluginPreparesIsThereWhenTheGameStarts()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		qputenv("MPQDRAFT_TEST_PREPARE_FILE", inTemp("prepared.txt").toLocal8Bit());
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.prepared"), QString("prepared"));
	}

	void aPluginCanStopTheGameFromStarting()
	{
		const std::string reportFile = startCollecting();
		qputenv("MPQDRAFT_TEST_PREPARE", "fail");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")}, 0, 8000);
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(run.report.count("launch.pid"), 1);
		QVERIFY(!run.report.contains("plugin.initialized"));
		QVERIFY(!run.report.contains("open"));
		QCOMPARE(describeGameErrors(reports), std::string("Test plugin 2: Not prepared"));
	}

	void aPluginThatStopsTheGameWithoutSayingWhyIsReported()
	{
		const std::string reportFile = startCollecting();
		qputenv("MPQDRAFT_TEST_PREPARE", "silentfail");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")}, 0, 8000);
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(!run.bPatcherResult);
		QVERIFY(!run.report.contains("open"));
		QCOMPARE(describeGameErrors(reports), std::string("Test plugin 2: Stopped the game from starting, without saying why"));
	}

	void aWarningWhilePreparingTheGameIsCollectedAndTheGameStarts()
	{
		const std::string reportFile = startCollecting();
		qputenv("MPQDRAFT_TEST_PREPARE", "warn");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(run.bFinished);
		QCOMPARE((int)reports.size(), 1);
		QCOMPARE(reports[0].severity, (unsigned int)MPQDRAFT_REPORT_WARNING);
		QCOMPARE(reports[0].message, std::string("Barely prepared"));
	}

	void aPluginCanStopTheGameWhenNothingCollectsTheReports()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "fail");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")}, 0, 8000);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bPatcherResult);
		QVERIFY(!run.report.contains("open"));
	}

	void pluginsPrepareTheGameInTheOrderTheyAreLoaded()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {},
			{besideTests("TestPlugin2.dll"), besideTests("TestPluginRelated.dll")});
		QVERIFY(run.bFinished);
		// The latest first
		QCOMPARE(run.report.values("launch.ownmodule.file"), QStringList({"TestPluginRelated.dll", "TestPlugin2.dll"}));
	}

	void pluginsAfterOneThatStopsTheGameAreNotAsked()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "fail");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {},
			{besideTests("TestPlugin2.dll"), besideTests("TestPluginRelated.dll")}, 0, 8000);
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(run.report.values("launch.ownmodule.file"), QStringList({"TestPlugin2.dll"}));
	}

	void theGameIsPreparedOnceEvenIfItRestartsItself()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		const GameRun run = runGame("full", {"spawn", "open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("launch.pid"), 1);
		QCOMPARE(run.report.count("plugin.initialized"), 2);
	}

	// Its DllMain reports "plugin.loaded=1" wherever it's loaded
	void anOldStylePluginIsOnlyLoadedInTheGame()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.loaded"), 1);
	}

	// In 2009, the game only called InitializePlugin. One that keeps what it's
	// asked outside the game could misbehave if asked again there.
	void anOldStylePluginIsOnlyInitializedInTheGame()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QVERIFY(!run.report.contains("plugin.identified"));
		QVERIFY(!run.report.contains("plugin.named"));
	}

	// A DLL of the game's own is unloaded after MPQDraft's when the game exits.
	// MPQDraft's hooks are still in its imports, and have to let the calls
	// through to Storm, rather than use what MPQDraft has already put away.
	void aGameDLLCanUseStormWhileItIsUnloadedAtExit()
	{
		const QString other = writeArchive("other.mpq", {{"other.txt", "other"}});
		const QString patch = writeArchive("patch.mpq", {{"patch.txt", "from-patch"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "closeatexit:" + other}, {patch});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("exitclose"), QString("1"));
		QCOMPARE(run.value("exitopen"), QString("1"));
	}

	// Other threads, and the game's own DLLs as they're unloaded, can still
	// be reading from the mod as the game exits. Its MPQs used to be closed as
	// soon as the game called ExitProcess, and again as MPQDraft's DLL was
	// unloaded, which also called Storm under the loader lock.
	void theModCanStillBeReadAsTheGameExits()
	{
		const QString patch = writeArchive("patch.mpq", {{"patch.txt", "from-patch"}});
		for (const char* lpszEnd : {"exit", "return"})
		{
			QStringList commands = {"open:" + writeBaseArchive(), "readatexit:patch.txt"};
			if (QString(lpszEnd) == "exit")
				commands << "exit";
			const GameRun run = runGame("full", commands, {patch});
			QCOMPARE(run.value("exitread.patch.txt"), QString("from-patch"));
		}
	}

	// A plugin without PrepareGame is still loaded to find that out, and unloaded again
	void aNewStylePluginIsUnloadedAgainWhereTheGameIsStartedFrom()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.loaded"), 2);
		QCOMPARE(run.report.count("plugin.unloaded"), 1);
		QVERIFY(!run.report.contains("launch.pid"));
		QVERIFY(!GetModuleHandleA("TestPlugin2.dll"));
	}

	// --- Whether plugins can be used with the game that's there ---------------
	// The wizards ask before this, but a SEMPQ's player may have another version
	// of the game than its author, and only the patcher runs there

	void aPluginIsAskedAboutTheGamesProgramBeforeItStarts()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "ask");
		gameName = "StarCraft.exe";
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.values("canpatch.program"), QStringList({"StarCraft.exe"}));
		QCOMPARE(run.value("canpatch.pid"), QString::number(GetCurrentProcessId()));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	// The launcher isn't what the plugin is loaded in
	void aPluginIsAskedAboutTheGameRatherThanItsLauncher()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "ask");
		gameName = "StarCraft.exe";
		launcherName = "DummyGame.exe";
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.values("canpatch.program"), QStringList({"StarCraft.exe"}));
	}

	void aPluginThatRefusesTheGamesProgramStopsTheGameWithItsReason()
	{
		const std::string reportFile = startCollecting();
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")}, 0, 8000);
		const DWORD dwError = run.dwPatcherError;
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(dwError, (DWORD)ERROR_CANCELLED);
		QVERIFY(!run.report.contains("plugin.initialized"));
		QVERIFY(!run.report.contains("open"));
		QCOMPARE(describeGameErrors(reports), std::string("Test plugin 2: Wrong game version"));
	}

	void aPluginThatRefusesTheGamesProgramWithoutAReasonIsReportedWithTheProgram()
	{
		const std::string reportFile = startCollecting();
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		qputenv("MPQDRAFT_TEST_NO_MESSAGE", "1");
		gameName = "StarCraft.exe";
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")}, 0, 8000);
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(!run.bPatcherResult);
		QVERIFY(!run.report.contains("open"));
		QCOMPARE(describeGameErrors(reports), std::string("Test plugin 2: Can't be used with this copy of the game (StarCraft.exe, version 1.16.1.1)"));
	}

	// Nothing is prepared for a game that won't start
	void noPluginPreparesTheGameIfOneRefusesItsProgram()
	{
		const std::string reportFile = startCollecting();
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		// The second has no CanPatchExecutable, and comes first
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {},
			{besideTests("TestPluginRelated.dll"), besideTests("TestPlugin2.dll")}, 0, 8000);
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(!run.bPatcherResult);
		QVERIFY(!run.report.contains("launch.pid"));
		// Each plugin that refuses is reported
		QCOMPARE(describeGameErrors(reports), std::string("Related test plugin: Wrong game version\nTest plugin 2: Wrong game version"));
		QVERIFY(!GetModuleHandleA("TestPlugin2.dll"));
		QVERIFY(!GetModuleHandleA("TestPluginRelated.dll"));
	}

	// An old-style plugin isn't loaded outside the game, so it isn't asked
	void anOldStylePluginIsNotAskedAboutTheGamesProgram()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	// --- The plugin SDK's sample plugin ---------------------------------------
	// It's what plugin authors start from, so it has to work as its guide says

	// The messages of the reports with a severity, in order
	static QStringList messagesOf(const std::vector<GameReport>& reports, unsigned int severity)
	{
		QStringList messages;
		for (const GameReport& report : reports)
		{
			if (report.severity == severity)
				messages << QString::fromUtf8(report.message.c_str());
		}
		return messages;
	}

	// Gives the first plugin these values for its settings
	void giveSettings(const QByteArray& values)
	{
		QFile file(inTemp("values.txt"));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(values);
		file.close();
		firstPluginModules = {{SETTINGS_VALUES_MODULE_ID, inTemp("values.txt")}};
	}

	void theSamplePluginReportsTheFilesTheGameOpens()
	{
		const std::string reportFile = startCollecting();
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt", "read:missing.txt"}, {}, {besideTests("SamplePlugin.dll")});
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(run.bFinished);
		// The game still gets its files
		QCOMPARE(run.value("read.patch.txt"), QString("from-base"));
		QCOMPARE(run.value("read.missing.txt"), QString("(none)"));

		QVERIFY(!reports.empty());
		QCOMPARE(reports.front().plugin, std::string("File log (sample plugin)"));
		const QStringList info = messagesOf(reports, MPQDRAFT_REPORT_INFO);
		QVERIFY2(info.value(0).startsWith("Logging the files the game opens, in: ") && info.value(0).endsWith("DummyGame.exe"), qPrintable(info.join('|')));
		QVERIFY2(info.contains("MPQ opened: " + inTemp("base.mpq")), qPrintable(info.join('|')));
		QVERIFY2(info.contains("Opened: patch.txt"), qPrintable(info.join('|')));
		QVERIFY2(info.contains("Not found: missing.txt"), qPrintable(info.join('|')));
		QCOMPARE(info.last(), QString("The game asked for 2 files, of which 2 matched"));
		QVERIFY(messagesOf(reports, MPQDRAFT_REPORT_ERROR).isEmpty());
		QVERIFY(messagesOf(reports, MPQDRAFT_REPORT_WARNING).isEmpty());
	}

	// With a hook that passes calls on, the mod's MPQs still take priority
	void theSamplePluginLeavesTheModsFilesInPlace()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod}, {besideTests("SamplePlugin.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}

	void theSamplePluginFollowsItsSettings()
	{
		giveSettings("filter=PATCH\nlog_mpqs=0\nlimit=all\n");
		const std::string reportFile = startCollecting();
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt", "read:only-base.txt"}, {}, {besideTests("SamplePlugin.dll")});
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(run.bFinished);
		const QStringList info = messagesOf(reports, MPQDRAFT_REPORT_INFO);
		QCOMPARE(info.mid(1), QStringList({"Opened: patch.txt", "The game asked for 2 files, of which 1 matched"}));
	}

	void theSamplePluginStopsLoggingAtItsLimit()
	{
		QStringList commands = {"open:" + writeBaseArchive()};
		for (int i = 0; i < 103; i++)
			commands << "read:patch.txt";
		giveSettings("filter=\nlog_mpqs=0\nlimit=hundred\n");
		const std::string reportFile = startCollecting();
		const GameRun run = runGame("full", commands, {}, {besideTests("SamplePlugin.dll")});
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(run.bFinished);
		QCOMPARE(messagesOf(reports, MPQDRAFT_REPORT_INFO).filter("Opened: ").size(), 100);
		QCOMPARE(messagesOf(reports, MPQDRAFT_REPORT_WARNING).size(), 1);
		QCOMPARE(messagesOf(reports, MPQDRAFT_REPORT_INFO).last(), QString("The game asked for 103 files, of which 103 matched"));
	}

	void theSamplePluginSaysSoInAGameWithoutStorm()
	{
		const std::string reportFile = startCollecting();
		const GameRun run = runGame("nostorm", {}, {}, {besideTests("SamplePlugin.dll")});
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(run.bFinished);
		QCOMPARE(messagesOf(reports, MPQDRAFT_REPORT_WARNING), QStringList({"The game doesn't use Storm.dll, so there are no files to log"}));
	}

	// --- The log of what plugins report ----------------------------------------
	// As the command line prints it, and keeps it with --plugin-log

	void aReportIsLoggedWithItsSeverityAndPlugin()
	{
		QCOMPARE(formatGameReportLine({MPQDRAFT_REPORT_ERROR, "Plugin A", "Missing file"}), std::string("[error] Plugin A: Missing file"));
		QCOMPARE(formatGameReportLine({MPQDRAFT_REPORT_WARNING, "Plugin A", "Old version"}), std::string("[warning] Plugin A: Old version"));
		QCOMPARE(formatGameReportLine({MPQDRAFT_REPORT_INFO, "", "Started"}), std::string("[info] Started"));
		// As the game does, a severity that isn't known counts as an error
		QCOMPARE(formatGameReportLine({99, "Plugin A", "Odd"}), std::string("[error] Plugin A: Odd"));
	}

	// So that every line of the log can be told to be part of a report
	void aReportOfSeveralLinesIsIndentedInTheLog()
	{
		QCOMPARE(formatGameReportLine({MPQDRAFT_REPORT_INFO, "Plugin A", "First\nSecond\r\nThird\n"}),
			std::string("[info] Plugin A: First\n    Second\n    Third"));
	}

	void theLogIsWrittenToAFileInUTF8()
	{
		const std::string path = inTemp("plugins.log").toLocal8Bit().toStdString();
		QVERIFY(writeGameReportLog(path, {{MPQDRAFT_REPORT_INFO, "Caf\xC3\xA9", "Started"}, {MPQDRAFT_REPORT_ERROR, "Plugin B", "Missing \xD0\x96"}}));
		QFile file(inTemp("plugins.log"));
		QVERIFY(file.open(QIODevice::ReadOnly));
		QCOMPARE(file.readAll(), QByteArray("[info] Caf\xC3\xA9: Started\r\n[error] Plugin B: Missing \xD0\x96\r\n"));
	}

	// Rather than leaving the log of an earlier run, which would be taken for this one's
	void aLogWithoutReportsIsEmptiedAllTheSame()
	{
		const std::string path = inTemp("plugins.log").toLocal8Bit().toStdString();
		QVERIFY(writeGameReportLog(path, {{MPQDRAFT_REPORT_INFO, "Plugin A", "Earlier run"}}));
		QVERIFY(writeGameReportLog(path, {}));
		QCOMPARE(QFileInfo(inTemp("plugins.log")).size(), (qint64)0);
	}

	void aLogThatCantBeWrittenIsReported()
	{
		QVERIFY(!writeGameReportLog(inTemp("no such folder/plugins.log").toLocal8Bit().toStdString(), {}));
	}

	// --- Waiting for a debugger -------------------------------------------------
	// For plugin authors, as the command line's --wait-for-debugger

	void withTheDebuggerFlagTheGameWaitsForOneBeforeItsPluginsLoad()
	{
		QMultiMap<QString, QString> reportBefore;
		DebugSession session;
		whileGameRuns = [&]() {
			const DWORD dwGame = waitForDummyGame();
			// Long enough for the game to have run on, if it doesn't wait
			QTest::qSleep(2000);
			reportBefore = readReport();
			if (dwGame)
				session = debugUntilExit(dwGame, 20000);
		};
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")}, MPQD_WAIT_FOR_DEBUGGER);
		// Nothing of the plugin's had run in the game, nor had the game itself
		QVERIFY(!reportBefore.contains("plugin.initialized"));
		QVERIFY(!reportBefore.values("host.where").contains("game"));
		QVERIFY(!reportBefore.contains("open"));
		QVERIFY(session.bAttached);
		QVERIFY(session.bExited);
		// It stops once in the debugger, where the plugins are about to be loaded, and carries on from there
		QCOMPARE(session.nPatcherBreaks, 1);
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	// The same game without the flag, to show what the debugger sees then
	void withoutTheDebuggerFlagTheGameDoesNotStopInADebugger()
	{
		DebugSession session;
		whileGameRuns = [&]() {
			const DWORD dwGame = waitForDummyGame();
			if (dwGame)
				session = debugUntilExit(dwGame, 20000);
		};
		const GameRun run = runGame("full", {"sleep:1500", "open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(session.bAttached);
		QCOMPARE(session.nPatcherBreaks, 0);
		QVERIFY(run.bFinished);
	}

	// It's the plugins that are waited for
	void withoutPluginsTheDebuggerFlagWaitsForNothing()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {}, MPQD_WAIT_FOR_DEBUGGER, 10000);
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
	}

	// --- Patch MPQs ---------------------------------------------------------

	void withoutModsTheGameReadsItsOwnFiles()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-base"));
	}

	void patchMPQTakesPriorityOverTheGame()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}

	void gameFilesNotInThePatchMPQStillWork()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:only-base.txt", "read:missing.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.only-base.txt"), QString("base-only"));
		QCOMPARE(run.value("read.missing.txt"), QString("(none)"));
	}

	// They're opened before any of the game's code runs
	void patchMPQsAreAvailableBeforeTheGameOpensAnArchive()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}

	void patchMPQsReopenWhenTheGameOpensAnArchiveAgain()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "close", "open:" + writeBaseArchive(), "read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}

	// The wizard reverses its list to make the top entry win, so this order matters
	void theLastPatchMPQHasTheHighestPriority()
	{
		const QString first = writeArchive("first.mpq", {{"patch.txt", "from-first"}});
		const QString second = writeArchive("second.mpq", {{"patch.txt", "from-second"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt"}, {first, second});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-second"));
	}

	void patchMPQsCloseWithTheLastGameArchive()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "close", "read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("(none)"));
	}

	// Such as an archive opened with a function MPQDraft doesn't hook
	void closingAnArchiveMPQDraftDidNotSeeOpenLeavesThePatchMPQsOpen()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const QString other = writeArchive("other.mpq", {{"other.txt", "other"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "openunhooked:" + other, "close", "read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("openunhooked"), QString("1"));
		QCOMPARE(run.value("close"), QString("1"));
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}

	void aFailedCloseLeavesThePatchMPQsOpen()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"close", "read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("close"), QString("0"));
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}

	void aPluginsOwnArchiveDoesNotCloseThePatchMPQs_data()
	{
		QTest::addColumn<QString>("plugin");
		QTest::newRow("old style") << "TestPlugin.dll";
		QTest::newRow("new style") << "TestPlugin2.dll";
	}

	// A plugin may open an archive of its own when it starts, and close it
	// again, before the game has opened any
	void aPluginsOwnArchiveDoesNotCloseThePatchMPQs()
	{
		QFETCH(QString, plugin);

		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		qputenv("MPQDRAFT_TEST_INIT_ARCHIVE", writeArchive("own.mpq", {{"own.txt", "own"}}).toLocal8Bit());
		const GameRun run = runGame("full", {"read:patch.txt", "open:" + writeBaseArchive(), "close", "read:only-base.txt"},
			{mod}, {besideTests(plugin)});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.init.archive"), QString("1"));
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
		// The game's own archives still decide when they close
		QCOMPARE(run.value("read.only-base.txt"), QString("(none)"));
	}

	// As StarCraft 1.05 to 1.07 and Brood War 1.05 to 1.07 do
	void thePatchMPQsLoadOnAStormThatRefusesTheirFlag()
	{
		qputenv("MPQDRAFT_TEST_STORM_REFUSES_FLAGS", "1");
		const QString first = writeArchive("first.mpq", {{"patch.txt", "from-first"}, {"only-first.txt", "first-only"}});
		const QString second = writeArchive("second.mpq", {{"patch.txt", "from-second"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt", "read:only-first.txt", "read:only-base.txt"},
			{first, second}, {}, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-second"));
		QCOMPARE(run.value("read.only-first.txt"), QString("first-only"));
		QCOMPARE(run.value("read.only-base.txt"), QString("base-only"));
	}

	// --- More than the 8 MPQs and 8 plugins that used to be the most ----------

	void twentyPatchMPQsAllLoad()
	{
		QStringList mods;
		for (int i = 0; i < 20; i++)
		{
			mods += writeArchive(QString("mod%1.mpq").arg(i), {{"patch.txt", QString("from-mod%1").arg(i)},
				{QString("only%1.txt").arg(i), QString("only-in-%1").arg(i)}});
		}
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt", "read:only0.txt", "read:only11.txt", "read:only-base.txt"},
			mods, {}, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod19"));
		QCOMPARE(run.value("read.only0.txt"), QString("only-in-0"));
		QCOMPARE(run.value("read.only11.txt"), QString("only-in-11"));
		QCOMPARE(run.value("read.only-base.txt"), QString("base-only"));
	}

	void twelvePluginsAllLoad()
	{
		QStringList plugins;
		for (int i = 0; i < 12; i++)
		{
			const QString copy = inTemp(QString("Plugin%1.dll").arg(i));
			QVERIFY(QFile::copy(besideTests("TestPlugin.dll"), copy));
			plugins += copy;
		}
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, plugins, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.values("plugin.initialized").size(), 12);
	}

	void aMissingPatchMPQStopsTheGame()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {inTemp("missing.mpq")}, {}, 0, 8000);
		QVERIFY(!run.bFinished);
		QVERIFY(!run.report.contains("open"));
	}

	// The texts in the window with this title that one of this test program's
	// own games shows. Another run of the tests at the same time, such as of
	// another build, has games showing windows with the same title.
	static QString textsOfGameWindow(const char* lpszTitle)
	{
		const std::vector<DWORD> games = findDummyGames();
		QStringList texts;
		for (HWND hWindow = FindWindowExA(NULL, NULL, NULL, lpszTitle); hWindow; hWindow = FindWindowExA(NULL, hWindow, NULL, lpszTitle))
		{
			DWORD dwProcessID = 0;
			GetWindowThreadProcessId(hWindow, &dwProcessID);
			if (std::find(games.begin(), games.end(), dwProcessID) == games.end())
				continue;

			for (HWND hChild = GetWindow(hWindow, GW_CHILD); hChild; hChild = GetWindow(hChild, GW_HWNDNEXT))
			{
				char szText[1024] = "";
				GetWindowTextA(hChild, szText, sizeof(szText));
				texts.append(QString::fromLocal8Bit(szText));
			}
			break;
		}
		return texts.join('|');
	}

	void aPatchMPQThatCantBeLoadedIsNamedWithItsError()
	{
		QString shown;
		whileGameRuns = [&shown]() {
			for (int i = 0; i < 60 && shown.isEmpty(); i++)
			{
				Sleep(100);
				shown = textsOfGameWindow("MPQDraft Error");
			}
		};
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {mod, inTemp("missing.mpq")}, {}, 0, 8000);
		whileGameRuns = nullptr;
		QVERIFY(!run.bFinished);
		if (shown.isEmpty())
			QSKIP("The game's error window can't be seen here, as without a desktop");
		QVERIFY2(shown.contains(inTemp("missing.mpq")), qPrintable(shown));
		QVERIFY2(shown.contains("(error 2)"), qPrintable(shown));
		QVERIFY2(!shown.contains("mod.mpq"), qPrintable(shown));
	}

	// --- Extended redirection -----------------------------------------------

	void extendedRedirectionAppliesToReadsFromASpecificArchive()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "readfrom:patch.txt"}, {mod}, {}, MPQD_EXTENDED_REDIR);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("readfrom.patch.txt"), QString("from-mod"));
	}

	void withoutExtendedRedirectionASpecificArchiveIsRespected()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "readfrom:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("readfrom.patch.txt"), QString("from-base"));
	}

	// --- Archives inside archives -------------------------------------------

	// The game's archive and the mod each have an archive by the same name
	// inside them, with a file that says which of the two it is. Returns the mod.
	QStringList writeArchivesWithAnArchiveInside() const
	{
		const QString baseInner = writeArchive("base-inner.mpq", {{"which.txt", "in-base"}, {"patch.txt", "from-base-inner"}});
		const QString modInner = writeArchive("mod-inner.mpq", {{"which.txt", "in-mod"}, {"patch.txt", "from-mod-inner"}});
		writeArchive("base.mpq", {{"patch.txt", "from-base"}, {"inner.mpq", baseInner}});
		return {writeArchive("mod.mpq", {{"patch.txt", "from-mod"}, {"inner.mpq", modInner}})};
	}

	// The ways the dummy game can open an archive inside the last one it opened.
	// Returns a value so that Qt Test doesn't take it for a test.
	bool waysToOpenAnArchiveInside()
	{
		QTest::addColumn<QString>("command");

		QTest::newRow("SFileOpenFileAsArchive, from GetProcAddress") << "openinmpqfrom";
		QTest::newRow("SFileOpenPathAsArchive, from GetProcAddress") << "openpathfrom";
		QTest::newRow("SFileOpenPathAsArchive, imported") << "openpathlate";
		return true;
	}

	void withoutExtendedRedirectionAnArchiveInsideTheGamesOwnIsOpenedFromIt_data() { waysToOpenAnArchiveInside(); }
	void withoutExtendedRedirectionAnArchiveInsideTheGamesOwnIsOpenedFromIt()
	{
		QFETCH(QString, command);

		const QStringList mod = writeArchivesWithAnArchiveInside();
		const GameRun run = runGame("full", {"open:" + inTemp("base.mpq"), command + ":inner.mpq", "read:which.txt"}, mod);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value(command), QString("1"));
		QCOMPARE(run.value("read.which.txt"), QString("in-base"));
	}

	void extendedRedirectionOpensTheModsArchiveInsideAnArchive_data() { waysToOpenAnArchiveInside(); }
	void extendedRedirectionOpensTheModsArchiveInsideAnArchive()
	{
		QFETCH(QString, command);

		const QStringList mod = writeArchivesWithAnArchiveInside();
		const GameRun run = runGame("full", {"open:" + inTemp("base.mpq"), command + ":inner.mpq", "read:which.txt"}, mod, {}, MPQD_EXTENDED_REDIR);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value(command), QString("1"));
		QCOMPARE(run.value("read.which.txt"), QString("in-mod"));
	}

	// Without a mod, there's nothing to redirect to
	void withoutPatchMPQsAnArchiveInsideTheGamesOwnIsOpenedFromIt_data() { waysToOpenAnArchiveInside(); }
	void withoutPatchMPQsAnArchiveInsideTheGamesOwnIsOpenedFromIt()
	{
		QFETCH(QString, command);

		const QString other = writeArchivesWithAnArchiveInside().first();
		const GameRun run = runGame("full", {"openat:2000:" + other, "open:" + inTemp("base.mpq"), command + ":inner.mpq", "read:which.txt"}, {},
			{besideTests("TestPlugin2.dll")}, MPQD_EXTENDED_REDIR);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value(command), QString("1"));
		QCOMPARE(run.value("read.which.txt"), QString("in-base"));
	}

	// Plugins are told of it, and it counts as one of the game's open archives, with or without extended redirection
	void anArchiveInsideAnArchiveIsSeenHoweverItIsOpened_data()
	{
		QTest::addColumn<QString>("command");
		QTest::addColumn<DWORD>("flags");
		QTest::addColumn<QString>("kind");

		QTest::newRow("SFileOpenFileAsArchive, from GetProcAddress") << "openinmpqfrom" << (DWORD)0 << "inmpq";
		QTest::newRow("SFileOpenPathAsArchive, from GetProcAddress") << "openpathfrom" << (DWORD)0 << "path";
		QTest::newRow("SFileOpenPathAsArchive, imported") << "openpathlate" << (DWORD)0 << "path";
		QTest::newRow("SFileOpenPathAsArchive, imported, with extended redirection") << "openpathlate" << (DWORD)MPQD_EXTENDED_REDIR << "path";
	}

	void anArchiveInsideAnArchiveIsSeenHoweverItIsOpened()
	{
		QFETCH(QString, command);
		QFETCH(DWORD, flags);
		QFETCH(QString, kind);

		const QStringList mod = writeArchivesWithAnArchiveInside();
		const GameRun run = runListingMPQs({"open:" + inTemp("base.mpq"), command + ":inner.mpq"}, mod, flags);
		QVERIFY(!run.bHung);
		QCOMPARE(run.value(command), QString("1"));
		const QString inner = flags & MPQD_EXTENDED_REDIR ? "from-mod-inner" : "from-base-inner";
		QCOMPARE(run.value("plugin.gameexit.open"),
			QString("patch:10000:mod.mpq:0=from-mod|file:1000:base.mpq:-=from-base|%1:1000:inner.mpq:-=%2").arg(kind, inner));
	}

	// --- Storm by another name ----------------------------------------------

	// Some builds of the games have StormAE.dll, which has to be hooked as Storm.dll is
	void extendedRedirectionWorksWithStormAE()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("stormae", {"open:" + writeBaseArchive(), "readfrom:patch.txt"}, {mod}, {}, MPQD_EXTENDED_REDIR);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("readfrom.patch.txt"), QString("from-mod"));
	}

	void aPluginIsToldWhenTheGameOpensAnMPQWithStormAE()
	{
		qputenv("MPQDRAFT_TEST_MPQ_CHANGES", "patch.txt");
		const GameRun run = runGame("stormae", {"open:" + writeBaseArchive(), "exit"}, writeMod(), {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("exiting"), QString("1"));
		QCOMPARE(run.value("plugin.mpqchanges"), QString("opened:file:1000:base.mpq:-=from-base"));
	}

	// The patch MPQs are loaded again as the game opens an MPQ, and the plugins are
	// told before the hook returns, which used to change the error code of an open that failed
	void theGamesErrorCodeIsKeptWhenThePluginsAreToldOfThePatchMPQs()
	{
		qputenv("MPQDRAFT_TEST_MPQ_CHANGES", "patch.txt");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "close", "openerror:" + inTemp("missing.mpq")},
			writeMod(), {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("openerror"), QString("0"));
		QCOMPARE(run.value("openerror.code"), QString::number(ERROR_FILE_NOT_FOUND));
		QVERIFY2(run.value("plugin.mpqchanges").contains("opened:patch"), qPrintable(run.value("plugin.mpqchanges")));
	}

	// Once a plugin has been told the game is exiting, it isn't told of MPQs, such as one it opens then
	void aPluginIsNotToldOfMPQsOnceTheGameIsExiting()
	{
		qputenv("MPQDRAFT_TEST_MPQ_CHANGES", "patch.txt");
		qputenv("MPQDRAFT_TEST_ON_EXIT", "1");
		qputenv("MPQDRAFT_TEST_EXIT_ARCHIVE", writeArchive("own.mpq", {{"own.txt", "own"}}).toLocal8Bit());
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "exit"}, writeMod(), {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.archive"), QString("1"));
		QCOMPARE(run.value("plugin.mpqchanges"), QString("opened:file:1000:base.mpq:-=from-base"));
	}

	// --- Plugins ------------------------------------------------------------

	void pluginsAreInitializedOnceInTheGame()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	// TestPlugin2 only exports the new-style entry point
	void newStylePluginsAreInitializedOnceInTheGame()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QCOMPARE(run.value("plugin.server"), QString("valid"));
	}

	void newStylePluginsAreToldTheyAreInTheGame()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("host.where"), QString("game"));
	}

	void newStylePluginsCanFindTheirModules()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.ownmodule"), QString("found"));
	}

	// Each plugin gets its own server, which only finds that plugin's files
	void eachNewStylePluginFindsItsOwnModules()
	{
		const QString first = inTemp("First.dll"), second = inTemp("Second.dll");
		QVERIFY(QFile::copy(besideTests("TestPlugin2.dll"), first));
		QVERIFY(QFile::copy(besideTests("TestPlugin2.dll"), second));

		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {first, second});
		QVERIFY(run.bFinished);
		QStringList found = run.report.values("plugin.ownmodule.file");
		found.sort();
		QCOMPARE(found, QStringList({"First.dll", "Second.dll"}));
	}

	// The patcher keeps file names in the system code page
	void newStylePluginsGetFileNamesInUTF8()
	{
		if (GetACP() != 1252)
			QSKIP("Expects code page 1252");

		const QString folder = tempDir->path() + QString::fromUtf8("/plugin\xC3\xA9");
		QVERIFY(QDir().mkpath(folder));
		const QString plugin = nativePath(folder + "/TestPlugin2.dll");
		QVERIFY(QFile::copy(besideTests("TestPlugin2.dll"), plugin));

		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {plugin});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.ownmodule"), QString("found"));
		QCOMPARE(run.value("plugin.ownmodule.utf8"), QString("1"));
	}

	void theServerWontOverflowANewStylePluginsBuffer()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.smallbuffer"), QString("refused"));
	}

	void oldAndNewStylePluginsWorkTogether()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {},
			{besideTests("TestPlugin.dll"), besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 2);
	}

	// --- What plugins are used with ----------------------------------------

	void newStylePluginsInTheGameAreToldTheProgramAndItsVersion()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("game.target"), QString("DummyGame.exe"));
		QCOMPARE(run.value("game.version"), QString("1.16.1.1"));
	}

	void newStylePluginsInTheGameAreToldTheGameFromItsProgramsName()
	{
		gameName = "StarCraft.exe";
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("game.game"), QString("starcraft"));
		QCOMPARE(run.value("game.target"), QString("StarCraft.exe"));
	}

	void aProgramNoGameHasIsNoGame()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("game.game"), QString(""));
	}

	// Old-style plugins are only known by their place in the list
	void newStylePluginsInTheGameAreToldTheOtherPlugins()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {},
			{besideTests("TestPlugin.dll"), besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("game.plugins"), QString("::|org.mpqdraft.test2:Test plugin 2:2.0"));
	}

	// The values and the file reach the game as modules, as MPQDraft gives them
	void newStylePluginsInTheGameAreToldTheirSettings()
	{
		QFile values(inTemp("values.txt"));
		QVERIFY(values.open(QIODevice::WriteOnly));
		values.write("player=Zeratul\nfast=1\nquality=low\n");
		values.close();
		QFile modFile(inTemp("mod-setting.dat"));
		QVERIFY(modFile.open(QIODevice::WriteOnly));
		modFile.write("the mod");
		modFile.close();
		firstPluginModules = {{SETTINGS_VALUES_MODULE_ID, inTemp("values.txt")}, {settingFileModuleID(0), inTemp("mod-setting.dat")}};

		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("game.settings"), QString("mod_file=the mod|player=Zeratul|fast=1|quality=low"));
	}

	void withoutSettingModulesPluginsInTheGameGetTheDefaults()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("game.settings"), QString("mod_file=|player=Raynor|fast=0|quality=high"));
	}

	// A plugin may ship a DLL of its own beside it, which the game's folder doesn't have
	void aPluginsOwnDLLsAreFoundBesideIt()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("helped/TestPluginHelped.dll")}, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.helper"), QString("42"));
	}

	// --- SEMPQs -------------------------------------------------------------

	// Makes a SEMPQ for the dummy game, with the plugins' modules given, and
	// runs it. Returns what was reported.
	GameRun runSEMPQ(const QStringList& commands, const std::vector<MPQDRAFTPLUGINMODULE>& modules = {})
	{
		SEMPQCreationParams params;
		params.outputPath = inTemp("mod.exe").toStdString();
		params.sempqName = "Mod";
		params.target.useRegistry = false;
		params.target.valueIsFullPath = false;
		params.target.programPath = besideTests("kernel/full/DummyGame.exe").toStdString();
		params.target.shuntCount = 0;
		params.target.flags = 0;
		params.target.parameters = commands.join(' ').toStdString();
		params.pluginModules = modules;
		if (adjustSEMPQ)
			adjustSEMPQ(params);

		GameRun run;
		SEMPQCreator creator(testSEMPQBinaries());
		CoreMessage error;
		if (!creator.createSEMPQ(params, nullptr, nullptr, error))
		{
			qWarning("Could not make the SEMPQ: %s", error.text().c_str());
			return run;
		}

		qputenv("MPQDRAFT_TEST_REPORT", inTemp("report.txt").toLocal8Bit());
		STARTUPINFOA si = {};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi = {};
		std::string commandLine = "\"" + params.outputPath + "\"";
		if (!CreateProcessA(NULL, &commandLine[0], NULL, NULL, FALSE, 0, NULL, nativePath(tempDir->path()).toLocal8Bit().constData(), &si, &pi))
			return run;
		if (WaitForSingleObject(pi.hProcess, DEFAULT_TIMEOUT_MS) != WAIT_OBJECT_0)
		{
			run.bHung = true;
			killDummyGames();
			TerminateProcess(pi.hProcess, 1);
			WaitForSingleObject(pi.hProcess, 5000);
		}
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);

		run.report = readReport();
		run.bFinished = run.report.contains("finished");
		return run;
	}

	static MPQDRAFTPLUGINMODULE module(DWORD dwComponentID, DWORD dwModuleID, const QString& path, BOOL bExecute)
	{
		MPQDRAFTPLUGINMODULE result = {};
		result.dwComponentID = dwComponentID;
		result.dwModuleID = dwModuleID;
		result.bExecute = bExecute;
		strncpy(result.szModuleFileName, path.toLocal8Bit().constData(), sizeof(result.szModuleFileName) - 1);
		return result;
	}

	// A mod for a SEMPQ, which is a program with the archive at its end: the
	// fake Storm reads lines, so the first one only ends what's before it
	QString writeSEMPQMod() const
	{
		QFile file(inTemp("sempqmod.mpq"));
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test archive");
		file.write("\nfirst.txt=unused\npatch.txt=from-mod\n");
		// A real MPQ is never smaller than this
		file.write(QByteArray("padding=") + QByteArray(100, 'x') + "\n");
		return inTemp("sempqmod.mpq");
	}

	// A key of this run's own. Every test deletes it afterwards, so two runs at the same time, such as of two builds, would otherwise take it from under each other's SEMPQs.
	static const char* testRegistryKey()
	{
		static const std::string key = "Software\\MPQDraftKernelTests-" + std::to_string(GetCurrentProcessId());
		return key.c_str();
	}

	static bool setTestRegistryValue(HKEY hRoot, const QString& value)
	{
		HKEY hKey;
		if (RegCreateKeyExA(hRoot, testRegistryKey(), 0, NULL, 0, KEY_WRITE, NULL, &hKey, NULL) != ERROR_SUCCESS)
			return false;
		const QByteArray bytes = value.toLocal8Bit();
		const bool bSet = RegSetValueExA(hKey, "Program", 0, REG_SZ, (const BYTE*)bytes.constData(), bytes.size() + 1) == ERROR_SUCCESS;
		RegCloseKey(hKey);
		return bSet;
	}

	static void deleteTestRegistryKeys()
	{
		RegDeleteKeyA(HKEY_CURRENT_USER, testRegistryKey());
		RegDeleteKeyA(HKEY_LOCAL_MACHINE, testRegistryKey());
	}

	void aSEMPQAppliesItsMPQ()
	{
		const QString mod = writeSEMPQMod();
		adjustSEMPQ = [&](SEMPQCreationParams& params) { params.mpqPath = mod.toStdString(); };
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive(), "read:patch.txt", "read:only-base.txt", "sleep:2500"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
		QCOMPARE(run.value("read.only-base.txt"), QString("base-only"));
	}

	void aSEMPQAppliesItsMPQWithLongParameters_data()
	{
		QTest::addColumn<int>("length");
		QTest::newRow("300 bytes") << 300;
		QTest::newRow("330 bytes") << 330;
		QTest::newRow("700 bytes") << 700;
	}

	void aSEMPQAppliesItsMPQWithLongParameters()
	{
		QFETCH(int, length);
		const QString mod = writeSEMPQMod();
		adjustSEMPQ = [&](SEMPQCreationParams& params) { params.mpqPath = mod.toStdString(); };
		QStringList commands = {"open:" + writeBaseArchive(), "read:patch.txt", "sleep:2500"};
		const int nPadding = length - commands.join(' ').size() - (int)strlen(" sleep:");
		QVERIFY(nPadding > 0);
		commands += "sleep:" + QString(nPadding, '0');
		QCOMPARE(commands.join(' ').size(), length);
		const GameRun run = runSEMPQ(commands);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}

	// As a game started from its own shortcut is, and as MPQDraft starts it
	void aSEMPQStartsTheGameInTheGamesFolder()
	{
		const GameRun run = runSEMPQ({"cwd", "sleep:2500"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("cwd").toLower(), besideTests("kernel/full").toLower());
	}

	// As Diablo needs, whose first process only starts the game again
	// Copies the dummy game into a folder of the temporary one
	void copyGameTo(const QString& folder)
	{
		QDir().mkpath(inTemp(folder));
		for (const char* lpszFile : {"DummyGame.exe", "Storm.dll", "ExitCloser.dll"})
			QVERIFY(QFile::copy(besideTests(QString("kernel/full/") + lpszFile), inTemp(folder + "/" + lpszFile)));
	}

	// A relative path is taken from the SEMPQ's own folder, so a mod can be
	// put in the game's folder and name the game alone. It used to be taken
	// from whatever folder the SEMPQ was started in, which runSEMPQ makes
	// another one.
	void aSEMPQFindsAProgramByAPathRelativeToItsOwnFolder()
	{
		copyGameTo("game");
		adjustSEMPQ = [&](SEMPQCreationParams& params) {
			params.outputPath = inTemp("game/mod.exe").toStdString();
			params.target.programPath = "DummyGame.exe";
		};
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()});
		QVERIFY(run.bFinished);
	}

	void aSEMPQFindsAProgramInAnotherFolderByARelativePath()
	{
		copyGameTo("game");
		QDir().mkpath(inTemp("mods"));
		adjustSEMPQ = [&](SEMPQCreationParams& params) {
			params.outputPath = inTemp("mods/mod.exe").toStdString();
			params.target.programPath = "..\\game\\DummyGame.exe";
		};
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()});
		QVERIFY(run.bFinished);
	}

	// The SEMPQ would be saved over the program it starts, if the path were
	// taken from the folder MPQDraft was started in
	void aSEMPQIsntSavedOverTheProgramItStartsByARelativePath()
	{
		copyGameTo("game");
		const QByteArray before = [&]() { QFile f(inTemp("game/DummyGame.exe")); f.open(QIODevice::ReadOnly); return f.readAll(); }();
		SEMPQCreationParams params;
		params.outputPath = inTemp("game/DummyGame.exe").toStdString();
		params.sempqName = "Mod";
		params.target.useRegistry = false;
		params.target.valueIsFullPath = false;
		params.target.programPath = "DummyGame.exe";
		params.target.shuntCount = 0;
		params.target.flags = 0;
		CoreMessage error;
		QVERIFY(!SEMPQCreator(testSEMPQBinaries()).createSEMPQ(params, nullptr, nullptr, error));
		QVERIFY2(QString::fromStdString(error.text()).contains("the program it starts"), error.text().c_str());
		QFile after(inTemp("game/DummyGame.exe"));
		QVERIFY(after.open(QIODevice::ReadOnly));
		QCOMPARE(after.readAll(), before);
	}

	void aSEMPQForAProgramByItsPathKeepsItsShuntCount()
	{
		adjustSEMPQ = [](SEMPQCreationParams& params) { params.target.shuntCount = 1; };
		const GameRun run = runSEMPQ({"spawn", "open:" + writeBaseArchive(), "sleep:2500"}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QCOMPARE(run.value("game.depth"), QString("1"));
	}

	// The patcher DLL and the plugins' modules are unpacked there, and deleted once the game has ended
	void aSEMPQLeavesNothingInTheTemporaryFolder()
	{
		GameRun run;
		QStringList left;
		{
			OwnTemporaryFolder temp(inTemp("temp"));
			run = runSEMPQ({"open:" + writeBaseArchive(), "sleep:2500"}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
			left = temp.contents();
		}
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QVERIFY2(left.isEmpty(), qPrintable(left.join(", ")));
	}

	// MPQDraft unpacks its patcher DLL there for each patch
	void theCommandLineLeavesNothingInTheTemporaryFolder()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const QString base = writeBaseArchive();
		qputenv("MPQDRAFT_TEST_REPORT", inTemp("report.txt").toLocal8Bit());

		QStringList left;
		{
			OwnTemporaryFolder temp(inTemp("temp"));
			std::string commandLine = "\"" + besideTests("MPQDraft.exe").toStdString() + "\" patch --target \""
				+ besideTests("kernel/full/DummyGame.exe").toStdString() + "\" --mpq \"" + mod.toStdString()
				+ "\" --plugin \"" + besideTests("TestPlugin2.dll").toStdString()
				+ "\" --params \"open:" + base.toStdString() + " read:patch.txt sleep:2500\"";
			STARTUPINFOA si = {};
			si.cb = sizeof(si);
			PROCESS_INFORMATION pi = {};
			QVERIFY(CreateProcessA(NULL, &commandLine[0], NULL, NULL, FALSE, 0, NULL, nativePath(tempDir->path()).toLocal8Bit().constData(), &si, &pi));
			const bool bEnded = WaitForSingleObject(pi.hProcess, DEFAULT_TIMEOUT_MS) == WAIT_OBJECT_0;
			if (!bEnded)
			{
				killDummyGames();
				TerminateProcess(pi.hProcess, 1);
				WaitForSingleObject(pi.hProcess, 5000);
			}
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
			QVERIFY(bEnded);
			left = temp.contents();
		}

		const QMultiMap<QString, QString> report = readReport();
		QCOMPARE(report.value("read.patch.txt"), QString("from-mod"));
		QCOMPARE(report.count("plugin.initialized"), 1);
		QVERIFY2(left.isEmpty(), qPrintable(left.join(", ")));
	}

	// As Diablo II and Warcraft III, which are started through a launcher
	void aSEMPQForALauncherPatchesTheGameItStarts()
	{
		QDir().mkpath(inTemp("d2"));
		QVERIFY(QFile::copy(besideTests("kernel/full/DummyGame.exe"), inTemp("d2/Launcher.exe")));
		QVERIFY(QFile::copy(besideTests("kernel/full/DummyGame.exe"), inTemp("d2/Game.exe")));
		QVERIFY(QFile::copy(besideTests("kernel/full/Storm.dll"), inTemp("d2/Storm.dll")));
		QVERIFY(QFile::copy(besideTests("kernel/full/ExitCloser.dll"), inTemp("d2/ExitCloser.dll")));
		adjustSEMPQ = [&](SEMPQCreationParams& params) {
			params.target.programPath = inTemp("d2/Launcher.exe").toStdString();
			params.target.targetFileName = "Game.exe";
		};
		const GameRun run = runSEMPQ({"spawnexe:" + inTemp("d2/Game.exe"), "open:" + writeBaseArchive(), "sleep:2500"},
			{module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("spawnexe"), QString("1"));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QCOMPARE(run.value("game.target"), QString("Game.exe"));
		QCOMPARE(run.value("game.depth"), QString("1"));
	}

	static void findProgramInRegistry(SEMPQCreationParams& params)
	{
		params.target.programPath.clear();
		params.target.useRegistry = true;
		params.target.registryKey = testRegistryKey();
		params.target.registryValue = "Program";
	}

	// The registry value is the program itself, so there are no file names
	void aSEMPQFindsAProgramByItsFullPathInTheRegistry()
	{
		QVERIFY(setTestRegistryValue(HKEY_CURRENT_USER, besideTests("kernel/full/DummyGame.exe")));
		adjustSEMPQ = [](SEMPQCreationParams& params) {
			findProgramInRegistry(params);
			params.target.valueIsFullPath = true;
		};
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive(), "sleep:2500"});
		QVERIFY(run.bFinished);
	}

	void aSEMPQFindsAProgramByItsFolderInTheRegistry()
	{
		QVERIFY(setTestRegistryValue(HKEY_CURRENT_USER, besideTests("kernel/full")));
		adjustSEMPQ = [](SEMPQCreationParams& params) {
			findProgramInRegistry(params);
			params.target.spawnFileName = params.target.targetFileName = "DummyGame.exe";
		};
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive(), "sleep:2500"});
		QVERIFY(run.bFinished);
	}

	// A leftover value for the user, shorter than the one for the computer, mustn't hide it
	void aSEMPQLooksForTheComputersValueAfterAUselessOneForTheUser()
	{
		QVERIFY(setTestRegistryValue(HKEY_CURRENT_USER, "C:\\gone"));
		if (!setTestRegistryValue(HKEY_LOCAL_MACHINE, besideTests("kernel/full")))
			QSKIP("The registry for the computer can't be written here");
		adjustSEMPQ = [](SEMPQCreationParams& params) {
			findProgramInRegistry(params);
			params.target.spawnFileName = params.target.targetFileName = "DummyGame.exe";
		};
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive(), "sleep:2500"});
		QVERIFY(run.bFinished);
	}

	// Its player may have another version of the game than whoever made it
	void aSEMPQAsksItsPluginsAboutTheGamesProgram()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "ask");
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive(), "sleep:2500"}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.values("canpatch.program"), QStringList({"DummyGame.exe"}));
		QVERIFY(run.value("canpatch.pid") != QString::number(GetCurrentProcessId()));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	// Besides that, nothing else of the plugin's runs before the game for a SEMPQ
	void aSEMPQHasItsPluginsPrepareTheGame()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		qputenv("MPQDRAFT_TEST_PREPARE_FILE", inTemp("prepared.txt").toLocal8Bit());
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive(), "sleep:2500"}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("launch.pid"), 1);
		QVERIFY(run.value("launch.pid") != QString::number(GetCurrentProcessId()));
		QCOMPARE(run.value("launch.target"), QString("DummyGame.exe"));
		QCOMPARE(run.value("launch.ownmodule.file"), QString("TestPlugin2.dll"));
		QCOMPARE(run.value("plugin.prepared"), QString("prepared"));
	}

	void aSEMPQRunsItsPlugins()
	{
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive(), "sleep:2500"}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	// So that a plugin's DLL finds DLLs of its own beside it, and files keep their extensions
	void aSEMPQUnpacksAPluginsFilesUnderTheirNames()
	{
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive(), "sleep:2500"}, {
			module(0x51440001, 0, besideTests("helped/TestPluginHelped.dll"), TRUE),
			module(0x51440001, 1, besideTests("helped/TestHelper.dll"), FALSE)});
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.helper"), QString("42"));
		QCOMPARE(run.value("plugin.helperfile"), QString("TestHelper.dll"));

		// In a folder of its own, which is gone once the game has ended
		const QFileInfo self(QString::fromUtf8(run.value("plugin.self").toUtf8()));
		QCOMPARE(self.fileName(), QString("TestPluginHelped.dll"));
		QVERIFY2(!self.exists(), qPrintable(self.filePath()));
		QVERIFY2(!self.dir().exists(), qPrintable(self.dir().path()));
		QVERIFY2(!QDir(self.dir().path() + "/..").exists(), qPrintable(self.dir().path() + "/.."));
	}

	// --- Exit ---------------------------------------------------------------

	void newStylePluginsAreToldWhenTheGameCallsExitProcess()
	{
		qputenv("MPQDRAFT_TEST_ON_EXIT", "1");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "exit"}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("exiting"), QString("1"));
		QCOMPARE(run.report.count("plugin.gameexit"), 1);
	}

	// The C runtime calls ExitProcess after main returns
	void newStylePluginsAreToldWhenTheGameReturnsFromMain()
	{
		qputenv("MPQDRAFT_TEST_ON_EXIT", "1");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QVERIFY(!run.bHung);
		QCOMPARE(run.report.count("plugin.gameexit"), 1);
	}

	// So that a plugin can still use its data while saving
	void newStylePluginsCanReadPatchMPQsWhenTheyStart()
	{
		qputenv("MPQDRAFT_TEST_INIT_READ", "1");
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {mod}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.init.read"), QString("from-mod"));
	}

	void oldStylePluginsCanReadPatchMPQsWhenTheyStart()
	{
		qputenv("MPQDRAFT_TEST_INIT_READ", "1");
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {mod}, {besideTests("TestPlugin.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.init.read"), QString("from-mod"));
	}

	// Plugins aren't initialized again when the patch MPQs are reopened
	void pluginsAreInitializedOnceWhenTheGameReopensItsArchives()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "close", "open:" + writeBaseArchive()}, {mod},
			{besideTests("TestPlugin.dll"), besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 2);
	}

	void newStylePluginsCanReadPatchMPQsWhenTheGameExits()
	{
		qputenv("MPQDRAFT_TEST_ON_EXIT", "1");
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "exit"}, {mod}, {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.read"), QString("from-mod"));
	}

	// --- Listing every open MPQ --------------------------------------------

	// Three MPQs, of which the middle one doesn't have patch.txt
	QStringList writeThreeMods() const
	{
		return {writeArchive("a.mpq", {{"patch.txt", "from-a"}}), writeArchive("b.mpq", {{"other.txt", "other"}}),
			writeArchive("c.mpq", {{"patch.txt", "from-c"}})};
	}

	// A patch MPQ, without which MPQDraft doesn't watch Storm
	QStringList writeMod() const
	{
		return {writeArchive("mod.mpq", {{"patch.txt", "from-mod"}})};
	}

	// Lists the open MPQs when the plugin starts, and again when the game exits
	// Lists the open MPQs, reading the file named from each
	GameRun runListingMPQs(const QStringList& commands, const QStringList& mpqs, DWORD dwFlags = 0, const char* lpszFile = "patch.txt")
	{
		qputenv("MPQDRAFT_TEST_ON_EXIT", "1");
		qputenv("MPQDRAFT_TEST_OPEN_MPQS", lpszFile);
		QStringList withExit = commands;
		withExit << "exit";
		return runGame("full", withExit, mpqs, {besideTests("TestPlugin2.dll")}, dwFlags);
	}

	// The game's code hasn't run yet
	void atInitializeOnlyThePatchMPQsAreOpen()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.init.open"),
			QString("patch:10002:c.mpq:2=from-c|patch:10001:b.mpq:1=(none)|patch:10000:a.mpq:0=from-a"));
	}

	void theGamesMPQsAreListedAndReadableOnceOpen()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open"),
			QString("patch:10002:c.mpq:2=from-c|patch:10001:b.mpq:1=(none)|patch:10000:a.mpq:0=from-a|file:1000:base.mpq:-=from-base"));
	}

	void openMPQsAreListedByPriority()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const QString high = writeArchive("high.mpq", {{"patch.txt", "from-high"}});
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive(), "openat:20000:" + high}, {mod});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open"),
			QString("file:20000:high.mpq:-=from-high|patch:10000:mod.mpq:0=from-mod|file:1000:base.mpq:-=from-base"));
	}

	void openMPQsWithTheSamePriorityAreListedInTheOrderOpened()
	{
		const QString other = writeArchive("other.mpq", {{"patch.txt", "from-other"}});
		const GameRun run = runListingMPQs({"open:" + other, "open:" + writeBaseArchive()}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open"),
			QString("patch:10000:mod.mpq:0=from-mod|file:1000:other.mpq:-=from-other|file:1000:base.mpq:-=from-base"));
	}

	void openMPQsSayHowTheyWereOpened()
	{
		const QString inner = writeArchive("inner.mpq", {{"patch.txt", "from-inner"}});
		const QString folder = writeArchive("folder.mpq", {{"patch.txt", "from-folder"}});
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive(), "openinmpq:" + inner, "openpath:" + folder}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("openinmpq"), QString("1"));
		QCOMPARE(run.value("openpath"), QString("1"));
		QCOMPARE(run.value("plugin.gameexit.open"),
			QString("patch:10000:mod.mpq:0=from-mod|file:1000:base.mpq:-=from-base|inmpq:1000:inner.mpq:-=from-inner|path:1000:folder.mpq:-=from-folder"));
	}

	void aClosedMPQIsNoLongerListed()
	{
		const QString other = writeArchive("other.mpq", {{"patch.txt", "from-other"}});
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive(), "open:" + other, "close"}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("close"), QString("1"));
		QCOMPARE(run.value("plugin.gameexit.open"), QString("patch:10000:mod.mpq:0=from-mod|file:1000:base.mpq:-=from-base"));
	}

	// They close when the game closes all its own MPQs
	void closedPatchMPQsAreNotListed()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive(), "close"}, {mod});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open.count"), QString("0"));
		QCOMPARE(run.value("plugin.gameexit.open"), QString(""));
	}

	void anMPQOpenedInAWayMPQDraftDoesNotSeeIsNotListed()
	{
		const QString other = writeArchive("other.mpq", {{"patch.txt", "from-other"}});
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive(), "openunhooked:" + other}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("openunhooked"), QString("1"));
		QCOMPARE(run.value("plugin.gameexit.open"), QString("patch:10000:mod.mpq:0=from-mod|file:1000:base.mpq:-=from-base"));
	}

	// A plugin's own archive, opened and closed while it starts, is its business
	void anArchiveAPluginOpensWhileStartingIsNotListed()
	{
		qputenv("MPQDRAFT_TEST_INIT_ARCHIVE", writeArchive("own.mpq", {{"own.txt", "own"}}).toLocal8Bit());
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.init.archive"), QString("1"));
		QCOMPARE(run.value("plugin.gameexit.open"), QString("patch:10000:mod.mpq:0=from-mod|file:1000:base.mpq:-=from-base"));
	}

	// MPQDraft watches Storm for plugins too, when the game has it
	void withoutPatchMPQsTheGamesMPQsAreStillListed()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, {});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.init.open.count"), QString("0"));
		QCOMPARE(run.value("plugin.gameexit.open"), QString("file:1000:base.mpq:-=from-base"));
	}

	// Redirecting reads only makes sense when there are patch MPQs to win
	void withoutPatchMPQsReadsFromAnArchiveAreNotRedirected()
	{
		const QString other = writeArchive("other.mpq", {{"patch.txt", "from-other"}});
		const GameRun run = runGame("full", {"openat:2000:" + other, "open:" + writeBaseArchive(), "readfrom:patch.txt"}, {},
			{besideTests("TestPlugin2.dll")}, MPQD_EXTENDED_REDIR);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("readfrom.patch.txt"), QString("from-base"));
	}

	void pluginsWorkInAGameWithoutStorm()
	{
		qputenv("MPQDRAFT_TEST_OPEN_MPQS", "patch.txt");
		const GameRun run = runGame("nostorm", {}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QCOMPARE(run.value("plugin.init.open.count"), QString("0"));
	}

	// It may still load Storm, so it isn't stopped; that it never did is reported once it has ended
	void aGameWithoutStormIsLeftToRunWithPatchMPQs()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("nostorm", {}, {mod}, {}, 0, 8000);
		QVERIFY(run.bFinished);
	}

	// As a game might that loads Storm with LoadLibrary, or with a DLL of its own
	void patchMPQsAreLoadedWhenTheGameLoadsStormLater_data()
	{
		QTest::addColumn<DWORD>("flags");
		QTest::newRow("plain") << (DWORD)0;
		QTest::newRow("extended redirection") << (DWORD)MPQD_EXTENDED_REDIR;
	}

	void patchMPQsAreLoadedWhenTheGameLoadsStormLater()
	{
		QFETCH(DWORD, flags);
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("latestorm", {"readlate:patch.txt"}, {mod}, {}, flags, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("readlate.patch.txt"), QString("from-mod"));
	}

	void aPluginCanAskHowManyMPQsAreOpen()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.init.open.count"), QString("3"));
		QCOMPARE(run.value("plugin.gameexit.open.count"), QString("4"));
	}

	void theServerWontOverflowTheListOfOpenMPQs()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open.small"), QString("refused:4"));
	}

	void openMPQsHaveDistinctIDs()
	{
		const QString other = writeArchive("other.mpq", {{"patch.txt", "from-other"}});
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive(), "open:" + other}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open.ids"), QString("distinct"));
	}

	void aFileInNoMPQIsNotFoundInAny()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeThreeMods(), 0, "missing.txt");
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open"),
			QString("patch:10002:c.mpq:2=(none)|patch:10001:b.mpq:1=(none)|patch:10000:a.mpq:0=(none)|file:1000:base.mpq:-=(none)"));
	}

	// Storm alone would find it, as it searches every MPQ
	void aFileOnlyInTheGamesMPQIsOnlyFoundThere()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeThreeMods(), 0, "only-base.txt");
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open"),
			QString("patch:10002:c.mpq:2=(none)|patch:10001:b.mpq:1=(none)|patch:10000:a.mpq:0=(none)|file:1000:base.mpq:-=base-only"));
	}

	void aPluginCanAskTheSizeOfAFileInAnMPQ()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.init.open.read.size"), QString("6"));
	}

	void theServerWontOverflowABufferForAFileInAnMPQ()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.init.open.read.small"), QString("refused:6"));
	}

	// The ID stays the MPQ's for as long as it's open
	void anMPQCanBeReadByItsIDLaterOn()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open.stale"), QString("from-c"));
	}

	// The patch MPQs close when the game closes all its own, and get new IDs if they open again
	void aClosedMPQCannotBeReadByItsOldID()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive(), "close"}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open.stale"), QString("invalid"));
	}

	void aReopenedMPQHasANewID()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive(), "close", "open:" + writeBaseArchive()}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open.count"), QString("4"));
		QCOMPARE(run.value("plugin.gameexit.open.stale"), QString("invalid"));
	}

	void readingFromAnMPQThatIsNotOpenFails()
	{
		const GameRun run = runListingMPQs({"open:" + writeBaseArchive()}, writeThreeMods());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.open.badid"), QString("invalid"));
	}

	// --- Being told when MPQs open and close -------------------------------

	// Runs the game with a plugin that's told of each MPQ that opens or
	// closes, and reads patch.txt from it then
	GameRun runWatchingMPQs(const QStringList& commands, const QStringList& mpqs)
	{
		qputenv("MPQDRAFT_TEST_MPQ_CHANGES", "patch.txt");
		QStringList withExit = commands;
		withExit << "exit";
		return runGame("full", withExit, mpqs, {besideTests("TestPlugin2.dll")});
	}

	// The patch MPQs were open before the plugin started, and closing them as
	// the game exits isn't told
	void aPluginIsToldWhenTheGameOpensAnMPQ()
	{
		const GameRun run = runWatchingMPQs({"open:" + writeBaseArchive()}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("exiting"), QString("1"));
		QCOMPARE(run.value("plugin.mpqchanges"), QString("opened:file:1000:base.mpq:-=from-base"));
	}

	void aPluginIsToldWhenTheGameClosesAnMPQ()
	{
		const QString other = writeArchive("other.mpq", {{"patch.txt", "from-other"}});
		const GameRun run = runWatchingMPQs({"open:" + writeBaseArchive(), "open:" + other, "close"}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.mpqchanges"),
			QString("opened:file:1000:base.mpq:-=from-base|opened:file:1000:other.mpq:-=from-other|closed:file:1000:other.mpq:-=invalid"));
	}

	void thePatchMPQsClosingWithTheGamesLastAreToldAfterIt()
	{
		const GameRun run = runWatchingMPQs({"open:" + writeBaseArchive(), "close"}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.mpqchanges"),
			QString("opened:file:1000:base.mpq:-=from-base|closed:file:1000:base.mpq:-=invalid|closed:patch:10000:mod.mpq:0=invalid"));
	}

	// The patch MPQs close in the reverse of the order they opened in
	void thePatchMPQsCloseLastOpenedFirst()
	{
		const QStringList mods = {
			writeArchive("first.mpq", {{"patch.txt", "from-first"}}),
			writeArchive("second.mpq", {{"patch.txt", "from-second"}})};
		const GameRun run = runWatchingMPQs({"open:" + writeBaseArchive(), "close", "open:" + writeBaseArchive()}, mods);
		QVERIFY(!run.bHung);
		const QString changes = run.value("plugin.mpqchanges");
		const int nSecondClosed = changes.indexOf("closed:patch:10001:second.mpq");
		const int nFirstClosed = changes.indexOf("closed:patch:10000:first.mpq");
		const int nFirstOpened = changes.indexOf("opened:patch:10000:first.mpq");
		const int nSecondOpened = changes.indexOf("opened:patch:10001:second.mpq");
		QVERIFY2(nSecondClosed >= 0 && nFirstClosed >= 0 && nFirstOpened >= 0 && nSecondOpened >= 0, qPrintable(changes));
		QVERIFY2(nSecondClosed < nFirstClosed, qPrintable(changes));
		QVERIFY2(nFirstOpened < nSecondOpened, qPrintable(changes));
	}

	void thePatchMPQsReopeningAreToldBeforeTheGamesMPQ()
	{
		const GameRun run = runWatchingMPQs({"open:" + writeBaseArchive(), "close", "open:" + writeBaseArchive()}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.mpqchanges"),
			QString("opened:file:1000:base.mpq:-=from-base|closed:file:1000:base.mpq:-=invalid|closed:patch:10000:mod.mpq:0=invalid"
				"|opened:patch:10000:mod.mpq:0=from-mod|opened:file:1000:base.mpq:-=from-base"));
	}

	void aPluginIsToldOfMPQsWithoutPatchMPQs()
	{
		const GameRun run = runWatchingMPQs({"open:" + writeBaseArchive()}, {});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.mpqchanges"), QString("opened:file:1000:base.mpq:-=from-base"));
	}

	// It isn't listed, so it isn't told either
	void anArchiveAPluginOpensWhileStartingIsNotTold()
	{
		qputenv("MPQDRAFT_TEST_INIT_ARCHIVE", writeArchive("own.mpq", {{"patch.txt", "own"}}).toLocal8Bit());
		const GameRun run = runWatchingMPQs({"open:" + writeBaseArchive()}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.init.archive"), QString("1"));
		QCOMPARE(run.value("plugin.mpqchanges"), QString("opened:file:1000:base.mpq:-=from-base"));
	}

	void anMPQOpenedInAWayMPQDraftDoesNotSeeIsNotTold()
	{
		const QString other = writeArchive("other.mpq", {{"patch.txt", "from-other"}});
		const GameRun run = runWatchingMPQs({"open:" + writeBaseArchive(), "openunhooked:" + other}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("openunhooked"), QString("1"));
		QCOMPARE(run.value("plugin.mpqchanges"), QString("opened:file:1000:base.mpq:-=from-base"));
	}

	// --- Being told of the game's first window ------------------------------

	// Runs the game with a plugin that's told of the game's first window
	GameRun runWatchingWindows(const QStringList& commands, const QStringList& mpqs = {})
	{
		qputenv("MPQDRAFT_TEST_WINDOW", "1");
		return runGame("full", commands, mpqs, {besideTests("TestPlugin2.dll")});
	}

	void aPluginIsToldOfAWindowThatIsVisibleWhenItIsCreated()
	{
		const GameRun run = runWatchingWindows({"windowvisible:main"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("windowvisible"), QString("1"));
		QCOMPARE(run.value("plugin.window"), QString("main:visible"));
	}

	void aPluginIsToldOfAWindowCreatedWithCreateWindowExW()
	{
		const GameRun run = runWatchingWindows({"windowwide:main"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("windowwide"), QString("1"));
		QCOMPARE(run.value("plugin.window"), QString("main:visible"));
	}

	void aPluginIsToldOfAHiddenWindowWhenItIsShown()
	{
		const GameRun run = runWatchingWindows({"window:main", "show"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("show"), QString("1"));
		QCOMPARE(run.value("plugin.window"), QString("main:visible"));
	}

	void aPluginIsNotToldOfAWindowThatStaysHidden()
	{
		const GameRun run = runWatchingWindows({"window:main"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("window"), QString("1"));
		QVERIFY(!run.report.contains("plugin.window"));
	}

	void aPluginIsOnlyToldOfTheFirstWindow()
	{
		const GameRun run = runWatchingWindows({"windowvisible:first", "windowvisible:second", "window:third", "show"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.window"), 1);
		QCOMPARE(run.value("plugin.window"), QString("first:visible"));
	}

	// Such as a helper window that's never shown
	void aHiddenWindowBeforeTheFirstOneShownIsPassedOver()
	{
		const GameRun run = runWatchingWindows({"window:helper", "windowvisible:main"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.window"), QString("main:visible"));
	}

	// The parent is shown in a way MPQDraft doesn't see, so its child is the
	// first visible window MPQDraft sees, and a message-only window the next
	void childAndMessageOnlyWindowsAreNotTheGamesWindow()
	{
		const GameRun run = runWatchingWindows({"window:parent", "showunseen", "windowchild:child", "windowmessage:message", "windowvisible:main"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("showunseen"), QString("1"));
		QCOMPARE(run.value("windowchild"), QString("1"));
		QCOMPARE(run.value("windowmessage"), QString("1"));
		QCOMPARE(run.value("plugin.window"), QString("main:visible"));
	}

	void aPluginIsToldOfAWindowCreatedThroughGetProcAddress()
	{
		const GameRun run = runWatchingWindows({"windowvia:main"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("windowvia"), QString("1"));
		QCOMPARE(run.value("plugin.window"), QString("main:visible"));
	}

	void aPluginIsToldOfAWindowShownThroughGetProcAddress()
	{
		const GameRun run = runWatchingWindows({"window:main", "showvia"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("showvia"), QString("1"));
		QCOMPARE(run.value("plugin.window"), QString("main:visible"));
	}

	// The game's code hasn't run yet, so it can't be the game's
	void aWindowAPluginShowsWhileStartingIsNotTheGamesWindow()
	{
		qputenv("MPQDRAFT_TEST_INIT_WINDOW", "1");
		const GameRun run = runWatchingWindows({"windowvisible:main"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.init.window"), QString("1"));
		QCOMPARE(run.report.count("plugin.window"), 1);
		QCOMPARE(run.value("plugin.window"), QString("main:visible"));
	}

	// On the thread that showed the window, with no lock held, so the server
	// can be used
	void aPluginCanUseTheServerWhenToldOfTheWindow()
	{
		const GameRun run = runWatchingWindows({"open:" + writeBaseArchive(), "windowvisible:main"}, writeMod());
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.window.thread"), QString("main"));
		QCOMPARE(run.value("plugin.window.mpqs"), QString("2"));
	}

	// The game may check why. The code is compared with what the game gets
	// without MPQDraft watching, as Wine's differs from Windows'.
	void aWindowThatCouldNotBeCreatedKeepsItsErrorCode()
	{
		const GameRun unwatched = runGame("full", {"windowbad"}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(unwatched.bFinished);
		QVERIFY(unwatched.value("windowbad") != QString("created"));
		QVERIFY(unwatched.value("windowbad") != QString("0"));
		QFile::remove(inTemp("report.txt"));

		const GameRun run = runWatchingWindows({"windowbad"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("windowbad"), unwatched.value("windowbad"));
		QVERIFY(!run.report.contains("plugin.window"));
	}

	void aGameWithWindowsRunsWithPluginsThatAreNotToldOfThem()
	{
		const GameRun run = runGame("full", {"window:main", "show", "windowvisible:second", "windowwide:third"}, {},
			{besideTests("TestPlugin.dll"), besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("show"), QString("1"));
		QCOMPARE(run.value("windowvisible"), QString("1"));
		QCOMPARE(run.value("windowwide"), QString("1"));
		QVERIFY(!run.report.contains("plugin.window"));
	}

	// --- Plugins that crash in the game --------------------------------------

	// Runs the game with plugins of which the one named crashes in the call
	// named, and returns what MPQDraft collected, as runCollectingReports does
	QStringList runWithACrash(const char* lpszCall, const QStringList& commands, const QStringList& plugins = {"TestPlugin2.dll"}, GameRun* lpRun = NULL)
	{
		qputenv("MPQDRAFT_TEST_CRASH", lpszCall);
		const std::string reportFile = inTemp("game-reports.txt").toLocal8Bit().toStdString();
		setReportFile(reportFile.c_str());

		QStringList paths;
		for (const QString& plugin : plugins)
			paths << besideTests(plugin);
		const GameRun run = runGame("full", commands, {}, paths, 0, 8000);
		if (lpRun)
			*lpRun = run;

		QStringList collected;
		for (const GameReport& report : readGameReports(reportFile))
			collected << QString("%1|%2|%3").arg(gameReportSeverityName(report.severity), QString::fromUtf8(report.plugin.c_str()), QString::fromUtf8(report.message.c_str()));
		return collected;
	}

	// The one error a crash is reported as: the plugin, the call, the
	// exception, where in which file it happened, and the log with the
	// details, which has to be there. The game's own crash is under no plugin,
	// and one in a plugin outside a call of ours names no call.
	static bool isCrashReport(const QStringList& reports, const QString& plugin, const QString& call, const QString& file)
	{
		const QString start = plugin.isEmpty() ? "error||The game crashed" : call.isEmpty() ? "error|" + plugin + "|Crashed" : "error|" + plugin + "|Crashed in " + call;
		const QRegularExpression expected("^" + QRegularExpression::escape(start + " (exception 0xC0000005 at " + file + "+0x") + "[0-9A-F]+\\)\\. The details are in (.+\\.txt)\\.$");
		const QRegularExpressionMatch match = reports.size() == 1 ? expected.match(reports.first()) : QRegularExpressionMatch();
		if (match.hasMatch())
		{
			QFile log(match.captured(1));
			const bool bLogged = log.open(QIODevice::ReadOnly) && log.readAll().contains("EXCEPTION_ACCESS_VIOLATION");
			log.close();
			QFile::remove(match.captured(1));
			if (bLogged)
				return true;
			qWarning() << "No crash log at" << match.captured(1);
		}
		qWarning() << "Reports:" << reports;
		return false;
	}

	// Without a window that waits for the user, as the game is over anyway
	void aPluginThatCrashesInInitializePluginIsNamed()
	{
		GameRun run;
		const QStringList reports = runWithACrash("init", {"open:" + writeBaseArchive()}, {"TestPlugin2.dll"}, &run);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(isCrashReport(reports, "Test plugin 2", "InitializePlugin", "TestPlugin2.dll"));
	}

	// Old-style plugins have no name in the game, so their file's is used
	void anOldStylePluginThatCrashesIsNamedByItsFile()
	{
		GameRun run;
		const QStringList reports = runWithACrash("init", {"open:" + writeBaseArchive()}, {"TestPlugin.dll"}, &run);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(isCrashReport(reports, "TestPlugin.dll", "InitializePlugin", "TestPlugin.dll"));
	}

	void aPluginThatCrashesAsItIsLoadedIsNamed()
	{
		GameRun run;
		QStringList reports = runWithACrash("entry", {"open:" + writeBaseArchive()}, {"TestPlugin2.dll"}, &run);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(isCrashReport(reports, "Test plugin 2", "GetMPQDraftPlugin2", "TestPlugin2.dll"));

		QFile::remove(inTemp("game-reports.txt"));
		reports = runWithACrash("entry", {"open:" + writeBaseArchive()}, {"TestPlugin.dll"}, &run);
		QVERIFY(!run.bHung);
		QVERIFY(isCrashReport(reports, "TestPlugin.dll", "GetMPQDraftPlugin", "TestPlugin.dll"));
	}

	// The plugins loaded before it have started, and the game hasn't
	void ofSeveralPluginsTheOneThatCrashedIsNamed()
	{
		GameRun run;
		qputenv("MPQDRAFT_TEST_CRASH_ONLY", "TestPlugin.dll");
		const QStringList reports = runWithACrash("init", {"open:" + writeBaseArchive()}, {"TestPlugin2.dll", "TestPlugin.dll"}, &run);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(isCrashReport(reports, "TestPlugin.dll", "InitializePlugin", "TestPlugin.dll"));
		QCOMPARE(run.report.count("plugin.initialized"), 2);
	}

	void aPluginThatCrashesWhenAnMPQOpensIsNamed()
	{
		GameRun run;
		const QStringList reports = runWithACrash("mpq", {"open:" + writeBaseArchive(), "read:patch.txt"}, {"TestPlugin2.dll"}, &run);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(!run.report.contains("read.patch.txt"));
		QVERIFY(isCrashReport(reports, "Test plugin 2", "OnMPQChange", "TestPlugin2.dll"));
	}

	void aPluginThatCrashesWhenTheWindowIsShownIsNamed()
	{
		GameRun run;
		const QStringList reports = runWithACrash("window", {"windowvisible:main"}, {"TestPlugin2.dll"}, &run);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(isCrashReport(reports, "Test plugin 2", "OnGameWindow", "TestPlugin2.dll"));
	}

	void aPluginThatCrashesAsTheGameExitsIsNamed()
	{
		GameRun run;
		const QStringList reports = runWithACrash("exit", {"open:" + writeBaseArchive(), "exit"}, {"TestPlugin2.dll"}, &run);
		QVERIFY(!run.bHung);
		QVERIFY(isCrashReport(reports, "Test plugin 2", "OnGameExit", "TestPlugin2.dll"));
	}

	// Such as a plugin that tries an address to see if it can be read
	void anExceptionAPluginHandlesItselfIsNotACrash()
	{
		GameRun run;
		const QStringList reports = runWithACrash("handled", {"open:" + writeBaseArchive()}, {"TestPlugin2.dll"}, &run);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.handled"), QString("1"));
		QCOMPARE(reports, QStringList());
	}

	// As when the game is started by something that doesn't collect reports
	void aPluginThatCrashesEndsTheGameWhenNothingCollectsTheReports()
	{
		qputenv("MPQDRAFT_TEST_CRASH", "init");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")}, 0, 8000);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
	}

	// A crash in a plugin's own thread has no call of ours around it, so it's
	// told by the address it happened at
	void aPluginThatCrashesInItsOwnThreadIsNamed()
	{
		GameRun run;
		const QStringList reports = runWithACrash("thread", {"open:" + writeBaseArchive(), "sleep:5000"}, {"TestPlugin2.dll"}, &run);
		QCOMPARE(run.value("plugin.thread"), QString("1"));
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(isCrashReport(reports, "Test plugin 2", "", "TestPlugin2.dll"));
	}

	void anOldStylePluginThatCrashesInItsOwnThreadIsNamedByItsFile()
	{
		GameRun run;
		const QStringList reports = runWithACrash("thread", {"open:" + writeBaseArchive(), "sleep:5000"}, {"TestPlugin.dll"}, &run);
		QVERIFY(!run.bHung);
		QVERIFY(isCrashReport(reports, "TestPlugin.dll", "", "TestPlugin.dll"));
	}

	// It used to be shown in a window in the game, which held the game up,
	// with a log in the game's folder, which may not be writable
	void theGamesOwnCrashIsReported()
	{
		GameRun run;
		const QStringList reports = runWithACrash("none", {"open:" + writeBaseArchive(), "crash"}, {"TestPlugin2.dll"}, &run);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QCOMPARE(run.value("crashing"), QString("1"));
		QVERIFY(isCrashReport(reports, "", "", "DummyGame.exe"));
	}

	// --- Hooks plugins make through MPQDraft -----------------------------------

	// Runs the game with plugins that hook what's named
	GameRun runWithHooks(const char* lpszHooks, const QStringList& commands, const QStringList& plugins = {"TestPlugin2.dll"},
		const QStringList& mpqs = {}, DWORD dwFlags = 0)
	{
		qputenv("MPQDRAFT_TEST_HOOK", lpszHooks);
		QStringList paths;
		for (const QString& plugin : plugins)
			paths << besideTests(plugin);
		return runGame("full", commands, mpqs, paths, dwFlags, 8000);
	}

	GameRun runGameWithoutStormAndHooks()
	{
		qputenv("MPQDRAFT_TEST_HOOK", "openfile");
		return runGame("nostorm", {}, {}, {besideTests("TestPlugin2.dll")}, 0, 8000);
	}

	// The calls the SFileOpenFileEx hooks got, as "<plugin's file>:<file asked for>", in order
	static QStringList hookCalls(const GameRun& run)
	{
		QStringList calls = run.report.values("hook.call");
		std::reverse(calls.begin(), calls.end());
		return calls;
	}

	void aPluginCanHookAFunctionTheGameImports()
	{
		const GameRun run = runWithHooks("openfile", {"open:" + writeBaseArchive(), "read:patch.txt"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.hook.openfile"), QString("1"));
		QCOMPARE(hookCalls(run), QStringList({"TestPlugin2.dll:patch.txt"}));
		QCOMPARE(run.value("read.patch.txt"), QString("from-base"));
	}

	void aHookCanChangeWhatTheGameGets()
	{
		qputenv("MPQDRAFT_TEST_HOOK_RENAME", "other.txt>patch.txt");
		const GameRun run = runWithHooks("openfile", {"open:" + writeBaseArchive(), "read:other.txt"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.other.txt"), QString("from-base"));
	}

	// The hook passes the call on to MPQDraft's own hook, which redirects it
	void thePatchMPQsStillWorkBelowAPluginsHook()
	{
		qputenv("MPQDRAFT_TEST_HOOK_RENAME", "other.txt>patch.txt");
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runWithHooks("openfile", {"open:" + writeBaseArchive(), "readfrom:other.txt", "readfrom:only-base.txt"},
			{"TestPlugin2.dll"}, {mod}, MPQD_EXTENDED_REDIR);
		QVERIFY(run.bFinished);
		QCOMPARE(hookCalls(run), QStringList({"TestPlugin2.dll:other.txt", "TestPlugin2.dll:only-base.txt"}));
		QCOMPARE(run.value("readfrom.other.txt"), QString("from-mod"));
		QCOMPARE(run.value("readfrom.only-base.txt"), QString("base-only"));
	}

	void aHookAppliesToFunctionsFoundWithGetProcAddress()
	{
		const GameRun run = runWithHooks("openfile", {"open:" + writeBaseArchive(), "readvia:patch.txt"});
		QVERIFY(run.bFinished);
		QCOMPARE(hookCalls(run), QStringList({"TestPlugin2.dll:patch.txt"}));
		QCOMPARE(run.value("readvia.patch.txt"), QString("from-base"));
	}

	void aHookAppliesToDLLsTheGameLoadsLater()
	{
		const GameRun run = runWithHooks("openfile", {"open:" + writeBaseArchive(), "readlate:patch.txt"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("readlate.patch.txt"), QString("from-base"));
		QCOMPARE(hookCalls(run), QStringList({"TestPlugin2.dll:patch.txt"}));
	}

	// Each way a game can load a DLL, which then gets the hooks too
	void aHookAppliesToDLLsLoadedInOtherWays_data()
	{
		QTest::addColumn<QString>("command");
		QTest::newRow("LoadLibraryW") << "readlatew";
		QTest::newRow("LoadLibraryExA") << "readlateex";
		QTest::newRow("LoadLibraryExW") << "readlateexw";
		QTest::newRow("LoadLibraryExW from GetProcAddress") << "readlateexwvia";
	}

	void aHookAppliesToDLLsLoadedInOtherWays()
	{
		QFETCH(QString, command);
		const GameRun run = runWithHooks("openfile", {"open:" + writeBaseArchive(), command + ":patch.txt"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value(command + ".patch.txt"), QString("from-base"));
		QCOMPARE(hookCalls(run), QStringList({"TestPlugin2.dll:patch.txt"}));
	}

	// A DLL loaded only to read its resources has no imports to hook
	void aDLLLoadedAsDataIsLeftAlone()
	{
		const GameRun run = runWithHooks("openfile", {"loaddata:" + besideTests("kernel/full/LateReader.dll"), "read:x.txt"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("loaddata"), QString("1"));
	}

	// Not only in InitializePlugin: here it's made when the first MPQ opens
	void aHookCanBeMadeWhileTheGameRuns()
	{
		const GameRun run = runWithHooks("openfile onmpq", {"read:early.txt", "open:" + writeBaseArchive(), "read:patch.txt", "readlate:patch.txt"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.hook.openfile"), QString("1"));
		QCOMPARE(hookCalls(run), QStringList({"TestPlugin2.dll:patch.txt", "TestPlugin2.dll:patch.txt"}));
	}

	// Each hook calls the one made before it
	void thePluginThatHookedLastIsCalledFirst()
	{
		const GameRun run = runWithHooks("openfile", {"open:" + writeBaseArchive(), "read:patch.txt", "readvia:patch.txt"},
			{"TestPlugin2.dll", "TestPluginDiablo.dll"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.hook.openfile"), 2);
		QCOMPARE(hookCalls(run), QStringList({"TestPluginDiablo.dll:patch.txt", "TestPlugin2.dll:patch.txt",
			"TestPluginDiablo.dll:patch.txt", "TestPlugin2.dll:patch.txt"}));
		QCOMPARE(run.value("read.patch.txt"), QString("from-base"));
	}

	// The plugin reads a file itself as the game exits, which isn't a call from the game
	void aPluginsOwnCallsDoNotReachItsHook()
	{
		qputenv("MPQDRAFT_TEST_ON_EXIT", "1");
		const GameRun run = runWithHooks("openfile", {"open:" + writeBaseArchive(), "exit"});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.gameexit.read"), QString("from-base"));
		QCOMPARE(hookCalls(run), QStringList());
	}

	// They go to what its hook was given to call: the hook made before it. The
	// last plugin is told of the exit first.
	void aPluginsOwnCallsReachTheHooksMadeBeforeIts()
	{
		qputenv("MPQDRAFT_TEST_ON_EXIT", "1");
		const GameRun run = runWithHooks("openfile", {"open:" + writeBaseArchive(), "exit"}, {"TestPlugin2.dll", "TestPluginDiablo.dll"});
		QVERIFY(!run.bHung);
		QCOMPARE(run.report.count("plugin.gameexit.read"), 2);
		QCOMPARE(hookCalls(run), QStringList({"TestPlugin2.dll:patch.txt"}));
	}

	void aHookOnExitProcessLeavesPluginsToldOfTheExit()
	{
		qputenv("MPQDRAFT_TEST_ON_EXIT", "1");
		const GameRun run = runWithHooks("exit", {"open:" + writeBaseArchive(), "exit"});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.hook.exit"), QString("1"));
		QCOMPARE(run.value("hook.exit"), QString("1"));
		QCOMPARE(run.value("plugin.gameexit"), QString("1"));
	}

	void aHookOnCreateWindowLeavesPluginsToldOfTheWindow()
	{
		qputenv("MPQDRAFT_TEST_WINDOW", "1");
		GameRun run = runWithHooks("window", {"windowvisible:main"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.hook.window"), QString("1"));
		QCOMPARE(run.value("hook.window"), QString("main"));
		QCOMPARE(run.value("plugin.window"), QString("main:visible"));

		run = runWithHooks("window", {"windowvia:other"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("hook.window"), QString("other"));
		QCOMPARE(run.value("plugin.window"), QString("other:visible"));
	}

	// A window a plugin shows while the plugins load isn't the game's, also
	// when it goes through another plugin's hook
	void aHookedWindowShownWhilePluginsLoadIsNotTheGames()
	{
		qputenv("MPQDRAFT_TEST_WINDOW", "1");
		qputenv("MPQDRAFT_TEST_INIT_WINDOW", "1");
		const GameRun run = runWithHooks("window", {"windowvisible:main"}, {"TestPlugin2.dll", "TestPlugin.dll"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.window"), QString("main:visible"));
	}

	void aHookWithoutAnyWindowPluginChangesNothing()
	{
		const GameRun run = runWithHooks("window", {"windowvisible:main", "window:second", "show"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("hook.window"), QString("second"));
		QCOMPARE(run.value("show"), QString("1"));
	}

	void hooksThatCannotBeMadeAreRefused()
	{
		const GameRun run = runWithHooks("openfile errors", {"open:" + writeBaseArchive(), "read:patch.txt"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("hook.error.nomodule"), QString::number(ERROR_MOD_NOT_FOUND));
		QCOMPARE(run.value("hook.error.nofunction"), QString::number(ERROR_PROC_NOT_FOUND));
		QCOMPARE(run.value("hook.error.nohook"), QString::number(ERROR_INVALID_PARAMETER));
		QCOMPARE(run.value("hook.error.nooriginal"), QString::number(ERROR_INVALID_PARAMETER));
		QCOMPARE(run.value("hook.error.noserver"), QString::number(ERROR_INVALID_PARAMETER));
		QCOMPARE(run.value("hook.error.twice"), QString::number(ERROR_ALREADY_EXISTS));
		QCOMPARE(run.value("hook.error.shared"), QString::number(ERROR_INVALID_PARAMETER));
		QCOMPARE(run.value("hook.error.original"), QString("unset"));
		QCOMPARE(hookCalls(run), QStringList({"TestPlugin2.dll:patch.txt"}));
		QCOMPARE(run.value("read.patch.txt"), QString("from-base"));
	}

	void aGameWithoutStormRunsWithAPluginThatHooksIt()
	{
		const GameRun run = runGameWithoutStormAndHooks();
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.hook.openfile"), QString("error %1").arg(ERROR_MOD_NOT_FOUND));
	}

	// --- Interfaces plugins provide for each other ----------------------------

	// Runs the game with plugins that provide interfaces, if lpszWhat says so,
	// and ask for the one that the plugin with the ID lpszFrom provides
	GameRun runWithInterfaces(const char* lpszWhat, const char* lpszFrom, const QStringList& plugins, int version = 1)
	{
		if (lpszWhat)
			qputenv("MPQDRAFT_TEST_INTERFACE", lpszWhat);
		if (lpszFrom)
			qputenv("MPQDRAFT_TEST_INTERFACE_FROM", lpszFrom);
		qputenv("MPQDRAFT_TEST_INTERFACE_VERSION", QByteArray::number(version));
		QStringList paths;
		for (const QString& plugin : plugins)
			paths << besideTests(plugin);
		return runGame("full", {"open:" + writeBaseArchive(), "exit"}, {}, paths, 0, 8000);
	}

	// TestPluginRelated is loaded after TestPlugin2, and gets its interface as it starts
	void aPluginCanUseWhatAPluginLoadedBeforeItProvides()
	{
		const GameRun run = runWithInterfaces("provide", "org.mpqdraft.test2", {"TestPlugin2.dll", "TestPluginRelated.dll"});
		QVERIFY(!run.bHung);
		QCOMPARE(run.report.values("plugin.interface.provide.1"), QStringList({"1", "1"}));
		QVERIFY2(run.report.values("interface.init").contains("TestPluginRelated.dll:TestPlugin2.dll:v1"),
			qPrintable(run.report.values("interface.init").join(" | ")));
	}

	// Both plugins provide version 1, and each gets the one of the plugin it names
	void anInterfaceIsThatOfThePluginNamed()
	{
		const GameRun run = runWithInterfaces("provide", "org.mpqdraft.related", {"TestPlugin2.dll", "TestPluginRelated.dll"});
		QVERIFY(!run.bHung);
		QVERIFY2(run.report.values("interface.init").contains("TestPluginRelated.dll:TestPluginRelated.dll:v1"),
			qPrintable(run.report.values("interface.init").join(" | ")));
	}

	void aPluginCanProvideSeveralVersions()
	{
		const GameRun run = runWithInterfaces("provide", "org.mpqdraft.test2", {"TestPlugin2.dll", "TestPluginRelated.dll"}, 2);
		QVERIFY(!run.bHung);
		QCOMPARE(run.report.values("plugin.interface.provide.2"), QStringList({"1", "1"}));
		QVERIFY2(run.report.values("interface.init").contains("TestPluginRelated.dll:TestPlugin2.dll:v2"),
			qPrintable(run.report.values("interface.init").join(" | ")));
	}

	void aVersionThePluginDoesNotProvideIsNotFound()
	{
		const GameRun run = runWithInterfaces("provide", "org.mpqdraft.test2", {"TestPlugin2.dll", "TestPluginRelated.dll"}, 3);
		QVERIFY(!run.bHung);
		QVERIFY2(run.report.values("interface.init").contains(QString("TestPluginRelated.dll:error %1").arg(ERROR_NOT_FOUND)),
			qPrintable(run.report.values("interface.init").join(" | ")));
	}

	void aPluginThatProvidesNothingHasNoInterface()
	{
		const GameRun run = runWithInterfaces(NULL, "org.mpqdraft.test2", {"TestPlugin2.dll", "TestPluginRelated.dll"});
		QVERIFY(!run.bHung);
		QVERIFY2(run.report.values("interface.init").contains(QString("TestPluginRelated.dll:error %1").arg(ERROR_NOT_FOUND)),
			qPrintable(run.report.values("interface.init").join(" | ")));
	}

	void aPluginThatIsNotUsedHasNoInterface()
	{
		const GameRun run = runWithInterfaces("provide", "org.mpqdraft.missing", {"TestPlugin2.dll"});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("interface.init"), QString("TestPlugin2.dll:error %1").arg(ERROR_MOD_NOT_FOUND));
	}

	// TestPlugin is an old-style plugin, with the number 0x54455354
	void anOldStylePluginHasNoInterface()
	{
		const GameRun run = runWithInterfaces("provide", "0x54455354", {"TestPlugin.dll", "TestPlugin2.dll"});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("interface.init"), QString("TestPlugin2.dll:error %1").arg(ERROR_MOD_NOT_FOUND));
	}

	// TestPlugin2 is loaded first here, so TestPluginRelated hasn't provided
	// anything when it starts, but has when the game exits
	void whatAPluginLoadedLaterProvidesIsFoundOnceItHas()
	{
		const GameRun run = runWithInterfaces("provide", "org.mpqdraft.related", {"TestPlugin2.dll", "TestPluginRelated.dll"});
		QVERIFY(!run.bHung);
		QVERIFY2(run.report.values("interface.init").contains(QString("TestPlugin2.dll:error %1").arg(ERROR_NOT_FOUND)),
			qPrintable(run.report.values("interface.init").join(" | ")));
		QVERIFY2(run.report.values("interface.exit").contains("TestPlugin2.dll:TestPluginRelated.dll:v1"),
			qPrintable(run.report.values("interface.exit").join(" | ")));
	}

	void interfacesThatCannotBeProvidedOrGotAreRefused()
	{
		const GameRun run = runWithInterfaces("provide errors", "org.mpqdraft.test2", {"TestPlugin2.dll"});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("interface.error.twice"), QString::number(ERROR_ALREADY_EXISTS));
		QCOMPARE(run.value("interface.error.twice.kept"), QString("TestPlugin2.dll:v1"));
		QCOMPARE(run.value("interface.error.nointerface"), QString::number(ERROR_INVALID_PARAMETER));
		QCOMPARE(run.value("interface.error.noserver"), QString::number(ERROR_INVALID_PARAMETER));
		QCOMPARE(run.value("interface.error.getnoserver"), QString::number(ERROR_INVALID_PARAMETER));
		QCOMPARE(run.value("interface.error.getnoid"), QString::number(ERROR_INVALID_PARAMETER));
	}

	// Versions 1 and 2 are provided already
	void aPluginCanProvideThirtyTwoInterfaces()
	{
		const GameRun run = runWithInterfaces("provide errors", "org.mpqdraft.test2", {"TestPlugin2.dll"});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("interface.error.full"), QString("30:%1").arg(ERROR_NOT_ENOUGH_MEMORY));
	}

	// --- Reports from plugins in the game -----------------------------------

	// Runs the game with a plugin that reports to MPQDraft as it starts, and
	// returns what MPQDraft collected, as "<severity>|<plugin>|<message>"
	QStringList runCollectingReports(const QStringList& commands, const QString& plugin = "TestPlugin2.dll", GameRun* lpRun = NULL)
	{
		qputenv("MPQDRAFT_TEST_REPORTS", "1");
		const std::string reportFile = inTemp("game-reports.txt").toLocal8Bit().toStdString();
		setReportFile(reportFile.c_str());

		const GameRun run = runGame("full", commands, {}, {besideTests(plugin)}, 0, 8000);
		if (lpRun)
			*lpRun = run;

		QStringList collected;
		for (const GameReport& report : readGameReports(reportFile))
			collected << QString("%1|%2|%3").arg(gameReportSeverityName(report.severity), QString::fromUtf8(report.plugin.c_str()), QString::fromUtf8(report.message.c_str()));
		return collected;
	}

	// With the plugin's name, in the order they were made. An unknown
	// severity counts as an error, and a NULL message is nothing.
	void whatAPluginReportsInTheGameIsCollected()
	{
		GameRun run;
		const QStringList reports = runCollectingReports({"open:" + writeBaseArchive()}, "TestPlugin2.dll", &run);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.report"), QString("called"));
		QCOMPARE(reports, QStringList({"error|Test plugin 2|Missing file", "warning|Test plugin 2|Old version",
			"info|Test plugin 2|Started", QString::fromUtf8("info|Test plugin 2|Caf\xC3\xA9\n\tsecond\\line"),
			"error|Test plugin 2|Unknown severity"}));
	}

	void whatAPluginReportsAsTheGameExitsIsCollected()
	{
		qputenv("MPQDRAFT_TEST_ON_EXIT", "1");
		const QStringList reports = runCollectingReports({"open:" + writeBaseArchive(), "exit"});
		QCOMPARE(reports.size(), 6);
		QCOMPARE(reports.last(), QString("info|Test plugin 2|Exiting"));
	}

	// So that MPQDraft can say why the game ended
	void whatAPluginReportsBeforeItStopsTheGameIsCollected()
	{
		qputenv("MPQDRAFT_TEST_ABORT", "1");
		GameRun run;
		const QStringList reports = runCollectingReports({"open:" + writeBaseArchive()}, "TestPlugin2.dll", &run);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QCOMPARE(reports.size(), 5);
		QCOMPARE(reports.first(), QString("error|Test plugin 2|Missing file"));
		QCOMPARE(describeGameErrors(readGameReports(inTemp("game-reports.txt").toLocal8Bit().toStdString())),
			std::string("Test plugin 2: Missing file\nTest plugin 2: Unknown severity"));
	}

	// As when the game is started by something that doesn't collect them
	void aPluginCanReportWhenNothingCollectsTheReports()
	{
		qputenv("MPQDRAFT_TEST_REPORTS", "1");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.report"), QString("called"));
	}

	// Each request names its own file, so a game without one writes to none an earlier game had
	void aGameWithoutAReportFileWritesToNone()
	{
		qputenv("MPQDRAFT_TEST_REPORTS", "1");
		setReportFile(inTemp("game-reports.txt").toLocal8Bit().constData());
		const GameRun first = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(first.bFinished);
		QVERIFY(QFile::remove(inTemp("game-reports.txt")));

		setReportFile(NULL);
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QVERIFY(!QFile::exists(inTemp("game-reports.txt")));
	}

	// It wouldn't fit the patch context, so the game isn't started
	void aReportFileWithTooLongAPathIsRefused()
	{
		setReportFile(std::string(MPQDRAFT_MAX_PATH, 'x').c_str());
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()});
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(run.dwPatcherError, (DWORD)ERROR_INVALID_PARAMETER);
		QVERIFY(!run.bFinished);
	}

	// Nor is it for a language that isn't a language tag
	void aLanguageThatIsNotATagIsRefused()
	{
		setLanguage("not a tag");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()});
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(run.dwPatcherError, (DWORD)ERROR_INVALID_PARAMETER);
		QVERIFY(!run.bFinished);
	}

	// A request from another version of MPQDraft, of another size, is refused without reading it
	void aRequestOfAnotherSizeIsRefused()
	{
		MPQDraftPatchPtr patcher = (MPQDraftPatchPtr)GetProcAddress(hPatcherDLL, "MPQDraftPatch");
		QVERIFY(patcher);
		MPQDRAFTPATCHREQUEST request = {};
		request.cbSize = sizeof(request) - 4;
		request.lpszProgramPath = "C:\\Missing.exe";
		SetLastError(0);
		QVERIFY(!patcher(&request));
		QCOMPARE(GetLastError(), (DWORD)ERROR_INVALID_PARAMETER);
		SetLastError(0);
		QVERIFY(!patcher(NULL));
		QCOMPARE(GetLastError(), (DWORD)ERROR_INVALID_PARAMETER);
	}

	// Each game has a session of its own, so two can run at once and be waited for in either order
	void twoGamesCanRunAtOnce()
	{
		MPQDraftPatchStartPtr start = (MPQDraftPatchStartPtr)GetProcAddress(hPatcherDLL, "MPQDraftPatchStart");
		MPQDraftPatchWaitPtr wait = (MPQDraftPatchWaitPtr)GetProcAddress(hPatcherDLL, "MPQDraftPatchWait");
		QVERIFY(start && wait);

		const std::string program = besideTests("kernel/full/DummyGame.exe").toStdString();
		const std::string directory = nativePath(tempDir->path()).toStdString();
		const std::string firstReports = createGameReportFile(), secondReports = createGameReportFile();
		const std::string base = writeBaseArchive().toStdString();
		const std::string longer = "\"open:" + base + "\" \"sleep:1500\"", shorter = "\"open:" + base + "\"";

		MPQDRAFTPATCHREQUEST request = {};
		request.cbSize = sizeof(request);
		request.lpszProgramPath = program.c_str();
		request.lpszStartFolder = directory.c_str();
		request.lpszParameters = longer.c_str();
		request.lpszReportFile = firstReports.c_str();
		MPQDRAFTPATCHSESSION* lpFirst = start(&request);
		QVERIFY(lpFirst);
		request.lpszParameters = shorter.c_str();
		request.lpszReportFile = secondReports.c_str();
		MPQDRAFTPATCHSESSION* lpSecond = start(&request);
		QVERIFY(lpSecond);

		// The one started last ends first
		QElapsedTimer timer;
		timer.start();
		QVERIFY(wait(lpSecond));
		QVERIFY(wait(lpFirst));
		QCOMPARE(judgeGameReports(readGameReportFile(firstReports)), GAME_PATCHED);
		QCOMPARE(judgeGameReports(readGameReportFile(secondReports)), GAME_PATCHED);
		takeGameReports(firstReports);
		takeGameReports(secondReports);
	}

	void reportsSurviveBeingWrittenAndRead()
	{
		const GameReport report = {MPQDRAFT_REPORT_WARNING, "Tab\tbed \\ plugin", "Line one\r\nLine two\twith a tab and a \\"};
		const std::string line = formatGameReport(report);
		QCOMPARE(std::count(line.begin(), line.end(), '\n'), 1);
		QCOMPARE(std::count(line.begin(), line.end(), '\t'), 2);

		const std::vector<GameReport> parsed = parseGameReports(line + "not a report\n\n7\tPlugin\tSeverity seven\r\n" + line);
		QCOMPARE((int)parsed.size(), 3);
		QCOMPARE(parsed[0].severity, (unsigned int)MPQDRAFT_REPORT_WARNING);
		QCOMPARE(parsed[0].plugin, report.plugin);
		QCOMPARE(parsed[0].message, report.message);
		QCOMPARE(parsed[1].severity, (unsigned int)MPQDRAFT_REPORT_ERROR);
		QCOMPARE(parsed[1].message, std::string("Severity seven"));
		QCOMPARE(parsed[2].message, report.message);
	}

	void onlyErrorsAreDescribedToTheUser()
	{
		const std::vector<GameReport> reports = {{MPQDRAFT_REPORT_INFO, "A", "Started"}, {MPQDRAFT_REPORT_ERROR, "A", "Broken"},
			{MPQDRAFT_REPORT_WARNING, "B", "Careful"}, {MPQDRAFT_REPORT_ERROR, "", "Nameless"}};
		QCOMPARE(describeGameErrors(reports), std::string("A: Broken\nNameless"));
		QCOMPARE(describeGameErrors({reports[0], reports[2]}), std::string());
	}

	// MPQDraft's own errors have no plugin's name, and are told apart from the plugins'
	void thePatchersOwnErrorsAreToldFromThePlugins()
	{
		const std::vector<GameReport> reports = {{MPQDRAFT_REPORT_ERROR, "", "An MPQ could not be loaded.\n\nC:\\mod.mpq"}, {MPQDRAFT_REPORT_ERROR, "A", "Broken"},
			{MPQDRAFT_REPORT_WARNING, "", "Careful"}, {MPQDRAFT_REPORT_ERROR, "", "Second"}, {MPQDRAFT_REPORT_INFO, "B", "Started"}, {MPQDRAFT_REPORT_ERROR, "B", "Too"}};
		QCOMPARE(describeOwnErrors(reports), std::string("An MPQ could not be loaded.\n\nC:\\mod.mpq\n\nSecond"));
		QCOMPARE(describePluginErrors(reports), std::string("A: Broken\nB: Too"));
		QCOMPARE(describeOwnErrors({reports[1], reports[2]}), std::string());
		QCOMPARE(describePluginErrors({reports[0], reports[4]}), std::string());
	}

	// The patcher's notes on how the patch went are in the file too, and aren't reports
	void thePatchersNotesAreNotReports()
	{
		const std::string text = formatGameNote(GAME_NOTE_PATCHED) + formatGameReport({MPQDRAFT_REPORT_INFO, "A", "Started"}) + formatGameNote(GAME_NOTE_STOPPED);
		QCOMPARE(formatGameNote(GAME_NOTE_PATCHED), std::string("#patched\n"));
		QCOMPARE((int)parseGameReports(text).size(), 1);
	}

	void aPatchIsJudgedByWhatTheFileSays_data()
	{
		QTest::addColumn<QString>("text");
		QTest::addColumn<int>("outcome");

		const QString patched = "#patched\n", stopped = "#stopped\n";
		// The severities are MPQDRAFT_REPORT_ERROR, 1, MPQDRAFT_REPORT_WARNING, 2, and MPQDRAFT_REPORT_INFO, 3
		const QString ownError = "1\t\tAn MPQ could not be loaded.\n", pluginError = "1\tPlugin\tBroken\n", warning = "2\tPlugin\tCareful\n";
		QTest::newRow("nothing") << "" << (int)GAME_NOT_PATCHED;
		QTest::newRow("only a warning") << warning << (int)GAME_NOT_PATCHED;
		QTest::newRow("patched") << patched << (int)GAME_PATCHED;
		QTest::newRow("patched, with Windows line ends") << "#patched\r\n" << (int)GAME_PATCHED;
		QTest::newRow("patched, with a plugin's error") << patched + pluginError << (int)GAME_PATCHED;
		QTest::newRow("patched, and then the patcher's own error") << patched + ownError << (int)GAME_FAILED;
		QTest::newRow("the patcher's own error") << ownError << (int)GAME_FAILED;
		QTest::newRow("a plugin's error, such as a crash") << pluginError << (int)GAME_FAILED;
		QTest::newRow("stopped by a plugin") << stopped << (int)GAME_STOPPED_BY_PLUGIN;
		QTest::newRow("stopped by a plugin that reported an error") << pluginError + stopped << (int)GAME_STOPPED_BY_PLUGIN;
		QTest::newRow("a plugin's message that looks like a note") << "3\tPlugin\t#patched\n" << (int)GAME_NOT_PATCHED;
		QTest::newRow("patched in a second process after the first was stopped") << stopped + patched << (int)GAME_PATCHED;
	}

	void aPatchIsJudgedByWhatTheFileSays()
	{
		QFETCH(QString, text);
		QFETCH(int, outcome);
		QCOMPARE((int)judgeGameReports(text.toStdString()), outcome);
	}

	void aReportFilesTextCanBeRead()
	{
		QFile file(inTemp("reports.txt"));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("#patched\n1\t\tBroken\n");
		file.close();
		QCOMPARE(readGameReportFile(inTemp("reports.txt").toLocal8Bit().toStdString()), std::string("#patched\n1\t\tBroken\n"));
		QCOMPARE(readGameReportFile(inTemp("no-such-file.txt").toLocal8Bit().toStdString()), std::string());
		QCOMPARE(readGameReportFile(std::string()), std::string());
	}

	// As MPQDraft, the command line and SEMPQs do
	void reportsAreCollectedInATemporaryFileThatIsDeletedAfterwards()
	{
		const std::string reportFile = startCollecting();
		QVERIFY(!reportFile.empty());
		QVERIFY(QFile::exists(QString::fromLocal8Bit(reportFile.c_str())));

		qputenv("MPQDRAFT_TEST_REPORTS", "1");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);

		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QCOMPARE((int)reports.size(), 5);
		QCOMPARE(reports[0].message, std::string("Missing file"));
		QVERIFY(!QFile::exists(QString::fromLocal8Bit(reportFile.c_str())));

		// The next game's reports aren't collected
		const GameRun next = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(next.bFinished);
		QVERIFY(!QFile::exists(QString::fromLocal8Bit(reportFile.c_str())));
		QVERIFY(finishCollecting(std::string()).empty());
	}

	void aMissingReportFileHasNoReports()
	{
		QVERIFY(readGameReports(inTemp("no-such-file.txt").toLocal8Bit().toStdString()).empty());
	}

	// Known plugins, such as ThunderGraft, don't survive TerminatePlugin
	void oldStylePluginsAreNeverTerminated()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "exit"}, {}, {besideTests("TestPlugin.dll")});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("exiting"), QString("1"));
		QVERIFY(!run.report.contains("plugin.terminated"));
	}

	// The plugin shows its own error, so MPQDraft's would be a second one. A
	// dialog would keep the game waiting until the test kills it.
	void aNewStylePluginCanStopTheGameWithoutMPQDraftsError()
	{
		qputenv("MPQDRAFT_TEST_ABORT", "1");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")}, 0, 8000);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QVERIFY(!run.report.contains("open"));
		QVERIFY(!run.bHung);
	}

	// Its hooks stay in every import table, so it stays loaded, rather than leave them
	// pointing into memory that's gone for whatever calls them as the game exits
	void aPluginThatFailsIsNotUnloaded_data()
	{
		QTest::addColumn<QString>("plugin");
		QTest::newRow("new-style") << "TestPlugin2.dll";
		QTest::newRow("old-style") << "TestPlugin.dll";
	}

	void aPluginThatFailsIsNotUnloaded()
	{
		QFETCH(QString, plugin);
		qputenv("MPQDRAFT_TEST_ABORT", "1");
		qputenv("MPQDRAFT_TEST_HOOK", "exit");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests(plugin)}, 0, 8000);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QVERIFY(!run.report.contains("open"));
		// A new-style plugin is also loaded, and unloaded, as the game is about to start, outside it
		QCOMPARE(run.report.count("plugin.unloaded"), run.report.count("plugin.loaded") - 1);
	}

	void anOldStylePluginFailingStillGetsMPQDraftsError()
	{
		qputenv("MPQDRAFT_TEST_ABORT", "1");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin.dll")}, 0, 8000);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QVERIFY(!run.report.contains("open"));
		QVERIFY(run.bHung);
	}

	// --- Storm variants -----------------------------------------------------

	void aStormWithoutTheOptionalFunctionsWorks()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("minimal", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod}, {}, MPQD_EXTENDED_REDIR);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}

	// --- GetProcAddress -----------------------------------------------------

	// An ordinal is a small number in place of a name, and must not be read as a string
	void kernel32FunctionsCanBeLookedUpByOrdinal()
	{
		const GameRun run = runGame("full", {"kernelordinal:GetTickCount"}, {}, {}, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("kernelordinal.GetTickCount"), QString("same"));
	}

	void kernel32OrdinalsWorkWhileLoadingMPQsToo()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"kernelordinal:GetTickCount"}, {mod}, {}, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("kernelordinal.GetTickCount"), QString("same"));
	}

	void aKernel32OrdinalThatDoesNotExistIsNotFound()
	{
		const GameRun run = runGame("full", {"proc:kernel32:#65535"}, {}, {}, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("proc.kernel32.#65535"), QString("null"));
	}

	void kernel32FunctionsCanStillBeLookedUpByName()
	{
		const GameRun run = runGame("full", {"proc:kernel32:GetTickCount", "proc:kernel32:LoadLibraryA", "proc:kernel32:NoSuchFunction"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("proc.kernel32.GetTickCount"), QString("found"));
		QCOMPARE(run.value("proc.kernel32.LoadLibraryA"), QString("found"));
		QCOMPARE(run.value("proc.kernel32.NoSuchFunction"), QString("null"));
	}

	void functionsMissingFromThisStormAreNotFound_data()
	{
		QTest::addColumn<QString>("ordinal");
		QTest::addColumn<DWORD>("flags");

		// These two are always hooked
		QTest::newRow("SFileOpenFileAsArchive") << "293" << (DWORD)0;
		QTest::newRow("SFileOpenPathAsArchive") << "300" << (DWORD)0;

		// These two are only hooked with extended redirection
		QTest::newRow("SFileLoadFileEx") << "281" << (DWORD)MPQD_EXTENDED_REDIR;
		QTest::newRow("SFileLoadFileEx2") << "292" << (DWORD)MPQD_EXTENDED_REDIR;
	}

	// A game checks for an optional function this way. Finding one that isn't
	// there used to give it a hook that crashes when called.
	void functionsMissingFromThisStormAreNotFound()
	{
		QFETCH(QString, ordinal);
		QFETCH(DWORD, flags);

		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("minimal", {"proc:storm:#" + ordinal}, {mod}, {}, flags);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("proc.storm.#" + ordinal), QString("null"));
	}

	void optionalFunctionsInThisStormAreFound()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"proc:storm:#281", "proc:storm:#292", "proc:storm:#293", "proc:storm:#300"},
			{mod}, {}, MPQD_EXTENDED_REDIR);
		QVERIFY(run.bFinished);
		for (const QString& ordinal : {"281", "292", "293", "300"})
			QCOMPARE(run.value("proc.storm.#" + ordinal), QString("found"));
	}

	void aStormArchiveOpenedThroughGetProcAddressLoadsThePatchMPQs()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"openvia:" + writeBaseArchive(), "read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("openvia"), QString("1"));
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}

	// --- Injection ----------------------------------------------------------

	// Security software flags memory that is both writable and executable
	void theInjectedLoaderLeavesNoWritableExecutableMemory()
	{
		const GameRun run = runGame("full", {"writableexec"}, {}, {}, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("writableexec"), QString("0"));
	}

	// --- Telling why a patch failed -----------------------------------------

	// Runs the game as MPQDraft, its command line and SEMPQs do: collecting what the plugins and the patcher report, to show once the game has ended
	GameRun runGameCollecting(const QString& stormVariant, const QStringList& commands, const QStringList& mpqs = {},
		const QStringList& plugins = {}, DWORD dwFlags = 0, int timeoutMs = 8000)
	{
		const std::string reportFile = startCollecting();
		GameRun run = runGame(stormVariant, commands, mpqs, plugins, dwFlags, timeoutMs);
		run.reports = finishCollecting(reportFile);
		return run;
	}

	// What the patcher itself reported as errors, and what the plugins did
	static QString ownErrors(const GameRun& run)
	{
		return QString::fromUtf8(describeOwnErrors(run.reports).c_str());
	}

	static QString pluginErrors(const GameRun& run)
	{
		return QString::fromUtf8(describePluginErrors(run.reports).c_str());
	}

	// A 64-bit program that's on every 64-bit Windows, by a path that works from a 32-bit program, or an empty string on a 32-bit Windows. Started without anything to do, it just ends.
	static QString a64BitProgram()
	{
		char szWindows[MAX_PATH] = "";
		GetWindowsDirectoryA(szWindows, sizeof(szWindows));
		const QString path = QString::fromLocal8Bit(szWindows) + "\\Sysnative\\rundll32.exe";
		DWORD dwType = 0;
		return GetBinaryTypeA(path.toLocal8Bit().constData(), &dwType) && dwType == SCS_64BIT_BINARY ? path : QString();
	}

	void aProgramThatCannotBeStartedIsReportedWithTheError()
	{
		programOverride = inTemp("no-such-folder\\Game.exe");
		const GameRun run = runGameCollecting("full", {});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(run.dwPatcherError, (DWORD)ERROR_PATH_NOT_FOUND);
		QVERIFY2(ownErrors(run).contains("could not be started"), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains(programOverride), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains("(error 3)"), qPrintable(ownErrors(run)));
	}

	void a64BitProgramIsReportedAsOne()
	{
		programOverride = a64BitProgram();
		if (programOverride.isEmpty())
			QSKIP("There's no 64-bit program to try here");

		const GameRun run = runGameCollecting("full", {});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bPatcherResult);
		QVERIFY2(ownErrors(run).contains("64-bit"), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains(programOverride), qPrintable(ownErrors(run)));
	}

	// A game's own 64-bit helper used to be closed as soon as it started, and the game told that it couldn't be started
	void aPatchedGameCanStartA64BitProgram()
	{
		const QString helper = a64BitProgram();
		if (helper.isEmpty())
			QSKIP("There's no 64-bit program to try here");

		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt", "spawnexe:" + helper}, {mod});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
		QCOMPARE(run.value("spawnexe"), QString("1"));
	}

	// Each of these used to be a window in the game, which whoever started the game then knew nothing of
	void aGameWithoutStormIsReportedRatherThanShownInTheGame()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGameCollecting("nostorm", {}, {mod});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bPatcherResult);
		QVERIFY2(ownErrors(run).contains("does not appear to use MPQs"), qPrintable(ownErrors(run)));
		QVERIFY2(!ownErrors(run).contains("will now close"), qPrintable(ownErrors(run)));
	}

	void aGameThatLoadsStormLaterIsPatchedWithoutErrors()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGameCollecting("latestorm", {"readlate:patch.txt"}, {mod});
		QVERIFY(!run.bHung);
		QVERIFY2(run.bPatcherResult, qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).isEmpty(), qPrintable(ownErrors(run)));
		QCOMPARE(run.value("readlate.patch.txt"), QString("from-mod"));
	}

	void aPatchMPQThatCantBeLoadedIsReportedRatherThanShownInTheGame()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGameCollecting("full", {"open:" + writeBaseArchive()}, {mod, inTemp("missing.mpq")});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(!run.bPatcherResult);
		QVERIFY2(ownErrors(run).contains(inTemp("missing.mpq")), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains("(error 2)"), qPrintable(ownErrors(run)));
		QVERIFY2(!ownErrors(run).contains("will now close"), qPrintable(ownErrors(run)));
	}

	void aPluginThatCantBeLoadedIsReportedByItsFile()
	{
		const QString notAPlugin = writeArchive("broken.qdp", {{"not", "a DLL"}});
		const GameRun run = runGameCollecting("full", {"open:" + writeBaseArchive()}, {}, {notAPlugin});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(!run.bPatcherResult);
		QVERIFY2(ownErrors(run).contains("broken.qdp"), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains("could not be loaded"), qPrintable(ownErrors(run)));
	}

	// An old-style plugin can't say why itself
	void anOldStylePluginThatWontStartIsReported()
	{
		qputenv("MPQDRAFT_TEST_ABORT", "1");
		const GameRun run = runGameCollecting("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin.dll")});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(!run.bPatcherResult);
		QVERIFY2(ownErrors(run).contains("TestPlugin.dll"), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains("could not be started"), qPrintable(ownErrors(run)));
	}

	// It has told the user why itself, so MPQDraft has nothing to add, and whoever started the game is told that a plugin stopped it
	void aNewStylePluginThatStopsTheGameGetsNoErrorOfMPQDrafts()
	{
		qputenv("MPQDRAFT_TEST_ABORT", "1");
		const GameRun run = runGameCollecting("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(run.dwPatcherError, (DWORD)ERROR_CANCELLED);
		QCOMPARE(ownErrors(run), QString());
		QCOMPARE(pluginErrors(run), QString());
	}

	// What the plugin's crash is reported as says it all
	void aPluginThatCrashesGetsNoSecondError()
	{
		qputenv("MPQDRAFT_TEST_CRASH", "init");
		const GameRun run = runGameCollecting("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(ownErrors(run), QString());
		QVERIFY2(pluginErrors(run).contains("Crashed in InitializePlugin"), qPrintable(pluginErrors(run)));
	}

	// Whether the game was patched used to be guessed from how long it ran
	void aPatchedGameThatEndsAtOnceIsNoFailure()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGameCollecting("full", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
		QVERIFY(run.bPatcherResult);
		QVERIFY(run.reports.empty());
	}

	void aPatchedGameThatEndsAtOnceIsNoFailureWhenWaitedForSeparately()
	{
		startThenWait = true;
		const GameRun run = runGameCollecting("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bStarted);
		QVERIFY(run.bFinished);
		QVERIFY(run.bPatcherResult);
	}

	// If the game can't write to the file, nothing says that it was patched. A game that then ran for a while isn't called a failure for that: it's judged by how long it ran, as when nothing collects the reports.
	void aGameThatCannotNoteThatItWasPatchedIsJudgedByHowLongItRan_data()
	{
		QTest::addColumn<QStringList>("commands");
		QTest::addColumn<bool>("patched");
		QTest::newRow("for a while") << QStringList({"read:patch.txt", "sleep:2500"}) << true;
		QTest::newRow("for no time") << QStringList({"read:patch.txt"}) << false;
	}

	void aGameThatCannotNoteThatItWasPatchedIsJudgedByHowLongItRan()
	{
		QFETCH(QStringList, commands);
		QFETCH(bool, patched);

		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const std::string reportFile = startCollecting();
		QVERIFY(SetFileAttributesA(reportFile.c_str(), FILE_ATTRIBUTE_READONLY));
		const GameRun run = runGame("full", QStringList({"open:" + writeBaseArchive()}) + commands, {mod});
		SetFileAttributesA(reportFile.c_str(), FILE_ATTRIBUTE_NORMAL);
		const std::vector<GameReport> reports = finishCollecting(reportFile);

		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
		QCOMPARE((bool)run.bPatcherResult, patched);
		QVERIFY(reports.empty());
	}

	// As when the user closes Diablo II's launcher without starting the game
	void aGameItsLauncherNeverStartsIsReported()
	{
		gameName = "StarCraft.exe";
		launcherName = "Launcher.exe";
		launcherSkipsGame = true;
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGameCollecting("full", {"cwd", "sleep:2500"}, {mod});
		QVERIFY(run.bFinished);
		QVERIFY(!run.bPatcherResult);
		QVERIFY2(ownErrors(run).contains("Nothing was patched"), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains("Launcher.exe"), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains("StarCraft.exe"), qPrintable(ownErrors(run)));
	}

	void aGamePatchedThroughItsLauncherIsNoFailure()
	{
		gameName = "StarCraft.exe";
		launcherName = "Launcher.exe";
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGameCollecting("full", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod});
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
		QVERIFY(run.bPatcherResult);
		QVERIFY(run.reports.empty());
	}

	// With a shunt count, the game is only patched once it has started itself again, which this one never does
	void aGameThatNeverStartsItselfAgainIsReported()
	{
		shuntCount = 1;
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGameCollecting("full", {"open:" + writeBaseArchive(), "read:patch.txt", "sleep:2500"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-base"));
		QVERIFY(!run.bPatcherResult);
		QVERIFY2(ownErrors(run).contains("shunt count of 1"), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains("DummyGame.exe"), qPrintable(ownErrors(run)));
	}

	// Runs MPQDraft's command line, with what it prints sent to a file, as with ">" in a terminal. Returns its exit code, or -1 if it didn't end.
	int runCommandLine(const QString& arguments, QString& output)
	{
		SECURITY_ATTRIBUTES inheritable = {sizeof(inheritable), NULL, TRUE};
		const QString outputFile = inTemp("output.txt");
		HANDLE hOutput = CreateFileA(outputFile.toLocal8Bit().constData(), GENERIC_WRITE, FILE_SHARE_READ, &inheritable, CREATE_ALWAYS, 0, NULL);
		if (hOutput == INVALID_HANDLE_VALUE)
			return -1;

		std::string commandLine = "\"" + besideTests("MPQDraft.exe").toStdString() + "\" " + arguments.toStdString();
		STARTUPINFOA si = {};
		si.cb = sizeof(si);
		si.dwFlags = STARTF_USESTDHANDLES;
		si.hStdOutput = hOutput;
		si.hStdError = hOutput;
		PROCESS_INFORMATION pi = {};
		DWORD dwExitCode = (DWORD)-1;
		if (CreateProcessA(NULL, &commandLine[0], NULL, NULL, TRUE, 0, NULL, nativePath(tempDir->path()).toLocal8Bit().constData(), &si, &pi))
		{
			if (WaitForSingleObject(pi.hProcess, DEFAULT_TIMEOUT_MS) == WAIT_OBJECT_0)
				GetExitCodeProcess(pi.hProcess, &dwExitCode);
			else
			{
				killDummyGames();
				TerminateProcess(pi.hProcess, 1);
				WaitForSingleObject(pi.hProcess, 5000);
			}
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
		}
		CloseHandle(hOutput);

		QFile file(outputFile);
		if (file.open(QIODevice::ReadOnly))
			output = QString::fromLocal8Bit(file.readAll());
		return (int)dwExitCode;
	}

	void theCommandLinePrintsWhyThePatchFailed()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		QString output;
		const int exitCode = runCommandLine("patch --target \"" + besideTests("kernel/nostorm/DummyGame.exe") + "\" --mpq \"" + mod + "\"", output);
		QCOMPARE(exitCode, 1);
		QVERIFY2(output.contains("[error] The game does not appear to use MPQs"), qPrintable(output));
	}

	// It's what scripts go by, and a patched game that ends at once is no failure
	void theCommandLineSucceedsWhenAPatchedGameEndsAtOnce()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		qputenv("MPQDRAFT_TEST_REPORT", inTemp("report.txt").toLocal8Bit());
		QString output;
		const int exitCode = runCommandLine("patch --target \"" + besideTests("kernel/full/DummyGame.exe") + "\" --mpq \"" + mod
			+ "\" --params \"open:" + writeBaseArchive() + " read:patch.txt\"", output);
		QCOMPARE(readReport().value("read.patch.txt"), QString("from-mod"));
		QCOMPARE(exitCode, 0);
		QVERIFY2(!output.contains("failed"), qPrintable(output));
	}

	// --- Starting a game without waiting for it -----------------------------

	// MPQDraft's wizard starts the game and then waits elsewhere, so its window isn't stuck while the game runs
	void aGameCanBeStartedWithoutWaitingForItToEnd()
	{
		startThenWait = true;
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt", "sleep:2500"}, {mod}, {besideTests("TestPlugin2.dll")});
		QCOMPARE(run.dwPatcherError, (DWORD)0);
		QVERIFY(run.bStarted);
		QVERIFY(!run.bFinishedWhenStarted);
		QVERIFY(run.bFinished);
		QVERIFY(run.bPatcherResult);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	void waitingForAGameThatEndsWithinTwoSecondsCountsAsFailure()
	{
		startThenWait = true;
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()});
		QVERIFY(run.bStarted);
		QVERIFY(run.bFinished);
		QVERIFY(!run.bPatcherResult);
	}

	// The plugins are only called while the game is being started, on the thread that asks for it
	void pluginsPrepareOnTheThreadThatStartsTheGame()
	{
		startThenWait = true;
		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "sleep:2500"}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bStarted);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("launch.thread"), QString::number(run.dwStartThread));
	}

	void aPluginCanStopAGameStartedWithoutWaiting()
	{
		startThenWait = true;
		qputenv("MPQDRAFT_TEST_PREPARE", "silentfail");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bStarted);
		QCOMPARE(run.dwPatcherError, (DWORD)ERROR_CANCELLED);
		QVERIFY(!run.bFinished);
		QVERIFY(!run.report.contains("open"));
	}

	// --- The section the patch is passed to the game in -----------------------

	// The patcher names the section after its process's ID, and a game from an
	// earlier run keeps its section for as long as it runs. If this process has
	// got the ID that the one that started that game had, the name is taken,
	// and the section is that game's: not ours to write to, and maybe too small.
	void aSectionLeftByAnEarlierRunIsLeftAlone_data()
	{
		QTest::addColumn<QStringList>("suffixes");
		QTest::newRow("one") << QStringList({""});
		QTest::newRow("several") << QStringList({"", "_2", "_3"});
	}

	void aSectionLeftByAnEarlierRunIsLeftAlone()
	{
		QFETCH(QStringList, suffixes);

		const DWORD dwSize = 0x10000;
		std::vector<HANDLE> sections;
		std::vector<BYTE*> views;
		for (const QString& suffix : suffixes)
		{
			const QString name = QString("MPQDRAFT_%1_SECTION%2").arg(GetCurrentProcessId(), 8, 16, QChar('0')).arg(suffix);
			HANDLE hSection = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, dwSize, name.toLocal8Bit().constData());
			QVERIFY(hSection != NULL);
			QVERIFY2(GetLastError() != ERROR_ALREADY_EXISTS, "A section by that name was left by an earlier test");
			BYTE* lpView = (BYTE*)MapViewOfFile(hSection, FILE_MAP_WRITE, 0, 0, 0);
			QVERIFY(lpView != NULL);
			memset(lpView, 0xAB, dwSize);
			sections.push_back(hSection);
			views.push_back(lpView);
		}

		// Looked at once the game has got to its end, and then let go of, as a patcher waiting for one of them to go would never return
		bool bGameFinished = false, bLeftAlone = true;
		whileGameRuns = [&]() {
			QElapsedTimer timer;
			timer.start();
			while (!bGameFinished && timer.elapsed() < 15000)
			{
				QTest::qSleep(100);
				bGameFinished = readReport().contains("finished");
			}
			for (size_t i = 0; i < sections.size(); i++)
			{
				for (DWORD iByte = 0; iByte < dwSize; iByte++)
					bLeftAlone = bLeftAlone && views[i][iByte] == 0xAB;
				UnmapViewOfFile(views[i]);
				CloseHandle(sections[i]);
			}
		};

		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod});
		QVERIFY(bGameFinished);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
		QVERIFY2(bLeftAlone, "The patcher wrote to a section that wasn't its own");
	}

	// The patcher still waits for the game when its section has another name than usual
	void thePatcherWaitsForAGameWhoseSectionHadToBeNamedAnew()
	{
		const QString name = QString("MPQDRAFT_%1_SECTION").arg(GetCurrentProcessId(), 8, 16, QChar('0'));
		HANDLE hSection = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 0x10000, name.toLocal8Bit().constData());
		QVERIFY(hSection != NULL);

		// Let go of before the game has got to its end
		whileGameRuns = [&]() {
			QTest::qSleep(500);
			CloseHandle(hSection);
		};

		QElapsedTimer timer;
		timer.start();
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "sleep:3000"});
		QVERIFY(run.bFinished);
		QVERIFY2(timer.elapsed() >= 3000, "The patcher returned before the game had ended");
	}

	// --- The patcher's result -----------------------------------------------

	// A very short run is taken to mean that something went wrong in the game
	void aGameEndingWithinTwoSecondsCountsAsFailure()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()});
		QVERIFY(run.bFinished);
		QVERIFY(!run.bPatcherResult);
	}

	void aGameRunningLongerCountsAsSuccess()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "sleep:2500"});
		QVERIFY(run.bFinished);
		QVERIFY(run.bPatcherResult);
	}
};

QTEST_GUILESS_MAIN(KernelTests)
#include "tst_kernel.moc"
