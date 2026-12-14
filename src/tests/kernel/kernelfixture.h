/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// kernelfixture.h : What the kernel tests share, which run a dummy game with a
// fake Storm through the real patcher, so the code that runs inside the game's
// process gets tested too. See kernel/dummygame.cpp for the commands the game
// understands. Each tst_kernel_*.cpp tests one part of the patcher with it.

#ifndef KERNELFIXTURE_H
#define KERNELFIXTURE_H

#ifndef NOMINMAX
#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#endif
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
#include "common/FunctionCast.h"

static const int DEFAULT_TIMEOUT_MS = 30000;

struct GameRun
{
	bool bHung = false;		// The game had to be killed, most likely because of an error dialog
	bool bFinished = false;	// The game got to the end of its commands
	BOOL bPatcherResult = FALSE;	// Whether the result is that it was patched
	PatchResult result = PatchResult::Failed;	// What the patcher returned
	// With startThenWait: whether the game was started, the thread that was asked on, and whether the game had got to the end of its commands by then
	BOOL bStarted = FALSE;
	DWORD dwStartThread = 0;
	bool bFinishedWhenStarted = false;
	// With runSEMPQ: the SEMPQ's exit code
	DWORD dwExitCode = (DWORD)-1;
	// With runSEMPQ: the text of the message box the SEMPQ showed, which was closed, if it showed one
	QString sempqMessage;
	// With runGameCollecting: what was reported, by the plugins and the patcher itself
	std::vector<GameReport> reports;
	QMultiMap<QString, QString> report;

	QString value(const QString& key) const { return report.value(key, "(not reported)"); }
};

// The dummy games running now that this test program started, itself or through
// the SEMPQs it ran. Only those, so that another test program running at the
// same time, such as one from another build, keeps its own.
inline std::vector<DWORD> findDummyGames()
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
inline void killDummyGames()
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
inline QString moduleAt(DWORD dwProcessID, const void* lpAddress)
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
inline DebugSession debugUntilExit(DWORD dwProcessID, int timeoutMs)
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
inline QString windowsLanguage()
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

class KernelFixture : public QObject
{
	Q_OBJECT

protected:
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
	std::string language, reportFile, debugLogFolder;
	const MPQDRAFTHOST2* host = NULL;
	// The shortest run that counts as patched when there's nothing in a report
	// file to tell, which runGame's request has. A run of any length counts,
	// so that a test needn't keep the game running for it; one that needs a
	// game that ended early to count as failure says so.
	DWORD shortestRunMs = 1;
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
		MPQDraftPatchPtr patcher = FunctionCast<MPQDraftPatchPtr>(GetProcAddress(hPatcherDLL, "MPQDraftPatch"));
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
			parameters += (parameters.empty() ? "\"" : " \"") + command.toLocal8Bit().toStdString() + "\"";  // As the game reads it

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
		request.lpszDebugLogFolder = debugLogFolder.empty() ? NULL : debugLogFolder.c_str();
		request.dwShortestRunMs = shortestRunMs;

		GameRun run;
		QScopedPointer<QThread> thread(QThread::create([&]() {
			if (startThenWait)
			{
				MPQDraftPatchStartPtr start = FunctionCast<MPQDraftPatchStartPtr>(GetProcAddress(hPatcherDLL, "MPQDraftPatchStart"));
				MPQDraftPatchWaitPtr wait = FunctionCast<MPQDraftPatchWaitPtr>(GetProcAddress(hPatcherDLL, "MPQDraftPatchWait"));
				if (!start || !wait)
				{
					return;
				}

				run.dwStartThread = GetCurrentThreadId();
				MPQDRAFTPATCHSESSION* lpSession = NULL;
				run.result = start(&request, &lpSession);
				run.bStarted = run.result == PatchResult::Started;
				run.bFinishedWhenStarted = readReport().contains("finished");
				if (run.bStarted)
				{
					// Waiting calls no plugin, so it can be left to another thread
					QScopedPointer<QThread> waiter(QThread::create([&]() {
						run.result = wait(lpSession);
						run.bPatcherResult = run.result == PatchResult::Patched;
					}));
					waiter->start();
					waiter->wait();
				}
				return;
			}

			run.result = patcher(&request);
			run.bPatcherResult = run.result == PatchResult::Patched;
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

protected slots:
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
		qunsetenv("MPQDRAFT_SEMPQ_MESSAGES");
		host = NULL;
		language.clear();
		reportFile.clear();
		debugLogFolder.clear();
		shortestRunMs = 1;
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

protected:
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
		// A message box the SEMPQ shows itself is read and closed, so that it ends
		bool bEnded = false;
		for (const DWORD dwStart = GetTickCount(); GetTickCount() - dwStart < (DWORD)DEFAULT_TIMEOUT_MS;)
		{
			if (WaitForSingleObject(pi.hProcess, 200) == WAIT_OBJECT_0)
			{
				bEnded = true;
				break;
			}
			const QString message = closeMessageBoxOf(pi.dwProcessId);
			if (!message.isEmpty())
				run.sempqMessage = message;
		}
		if (!bEnded)
		{
			run.bHung = true;
			killDummyGames();
			TerminateProcess(pi.hProcess, 1);
			WaitForSingleObject(pi.hProcess, 5000);
		}
		else
			GetExitCodeProcess(pi.hProcess, &run.dwExitCode);
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);

		run.report = readReport();
		run.bFinished = run.report.contains("finished");
		return run;
	}

	// Closes a message box that a process shows, and returns its texts, or an empty string if it shows none
	static QString closeMessageBoxOf(DWORD dwProcessID)
	{
		for (HWND hWindow = FindWindowExA(NULL, NULL, "#32770", NULL); hWindow; hWindow = FindWindowExA(NULL, hWindow, "#32770", NULL))
		{
			DWORD dwOwner = 0;
			GetWindowThreadProcessId(hWindow, &dwOwner);
			if (dwOwner != dwProcessID || !IsWindowVisible(hWindow))
				continue;

			QStringList texts;
			for (HWND hChild = GetWindow(hWindow, GW_CHILD); hChild; hChild = GetWindow(hChild, GW_HWNDNEXT))
			{
				char szText[1024] = "";
				GetWindowTextA(hChild, szText, sizeof(szText));
				if (szText[0])
					texts.append(QString::fromLocal8Bit(szText));
			}
			PostMessageA(hWindow, WM_CLOSE, 0, 0);
			return texts.isEmpty() ? QString("(no text)") : texts.join('|');
		}
		return QString();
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

	// As Diablo needs, whose first process only starts the game again
	// Copies the dummy game into a folder of the temporary one
	void copyGameTo(const QString& folder)
	{
		QDir().mkpath(inTemp(folder));
		for (const char* lpszFile : {"DummyGame.exe", "Storm.dll", "ExitCloser.dll"})
			QVERIFY(QFile::copy(besideTests(QString("kernel/full/") + lpszFile), inTemp(folder + "/" + lpszFile)));
	}

	static void findProgramInRegistry(SEMPQCreationParams& params)
	{
		params.target.programPath.clear();
		params.target.useRegistry = true;
		params.target.registryKey = testRegistryKey();
		params.target.registryValue = "Program";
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
	// --- Being told of the game's first window ------------------------------

	// Runs the game with a plugin that's told of the game's first window
	GameRun runWatchingWindows(const QStringList& commands, const QStringList& mpqs = {})
	{
		qputenv("MPQDRAFT_TEST_WINDOW", "1");
		return runGame("full", commands, mpqs, {besideTests("TestPlugin2.dll")});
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
};

#endif // KERNELFIXTURE_H
