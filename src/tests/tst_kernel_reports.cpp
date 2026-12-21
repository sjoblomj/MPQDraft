/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_kernel_reports.cpp : What the game reports to whoever started it: plugins' reports, crashes, and
// why a patch failed

#include "tests/kernel/kernelfixture.h"

class KernelReportsTests : public KernelFixture
{
	Q_OBJECT

private slots:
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
		QCOMPARE(run.result, PatchResult::InvalidRequest);
		QVERIFY(!run.bFinished);
	}

	// Nor is it for a language that isn't a language tag
	void aLanguageThatIsNotATagIsRefused()
	{
		setLanguage("not a tag");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()});
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(run.result, PatchResult::InvalidRequest);
		QVERIFY(!run.bFinished);
	}

	// A request from another version of MPQDraft, of another size, is refused without reading it
	void aRequestOfAnotherSizeIsRefused()
	{
		MPQDraftPatchPtr patcher = FunctionCast<MPQDraftPatchPtr>(GetProcAddress(hPatcherDLL, "MPQDraftPatch"));
		QVERIFY(patcher);
		MPQDRAFTPATCHREQUEST request = {};
		request.cbSize = sizeof(request) - 4;
		request.lpszProgramPath = "C:\\Missing.exe";
		QCOMPARE(patcher(&request), PatchResult::InvalidRequest);
		QCOMPARE(patcher(NULL), PatchResult::InvalidRequest);
	}

	// Each game has a session of its own, so two can run at once and be waited for in either order
	void twoGamesCanRunAtOnce()
	{
		MPQDraftPatchStartPtr start = FunctionCast<MPQDraftPatchStartPtr>(GetProcAddress(hPatcherDLL, "MPQDraftPatchStart"));
		MPQDraftPatchWaitPtr wait = FunctionCast<MPQDraftPatchWaitPtr>(GetProcAddress(hPatcherDLL, "MPQDraftPatchWait"));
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
		MPQDRAFTPATCHSESSION* lpFirst = NULL;
		QCOMPARE(start(&request, &lpFirst), PatchResult::Started);
		QVERIFY(lpFirst);
		request.lpszParameters = shorter.c_str();
		request.lpszReportFile = secondReports.c_str();
		MPQDRAFTPATCHSESSION* lpSecond = NULL;
		QCOMPARE(start(&request, &lpSecond), PatchResult::Started);
		QVERIFY(lpSecond);

		// The one started last ends first
		QElapsedTimer timer;
		timer.start();
		QCOMPARE(wait(lpSecond), PatchResult::Patched);
		QCOMPARE(wait(lpFirst), PatchResult::Patched);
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

	// Which of the game's processes made a report is kept, and a report from
	// before the game started, which has none, is written as it always was
	void aReportsProcessSurvivesBeingWrittenAndRead()
	{
		GameReport report = {MPQDRAFT_REPORT_INFO, "A", "Started"};
		QCOMPARE(formatGameReport(report), std::string("3\tA\tStarted\n"));
		report.process = 2;
		const std::vector<GameReport> parsed = parseGameReports(formatGameReport(report) + "3\tB\tBefore\n");
		QCOMPARE((int)parsed.size(), 2);
		QCOMPARE(parsed[0].process, 2u);
		QCOMPARE(parsed[0].message, std::string("Started"));
		QCOMPARE(parsed[1].process, 0u);
		QCOMPARE(parsed[1].message, std::string("Before"));
	}

	// MpqFileLister's messages from a game that started itself again were
	// printed twice, mixed, with nothing to tell which process each came from
	void reportsNameTheirProcessOnlyWhenTheGameStartedItselfAgain()
	{
		GameReport first = {MPQDRAFT_REPORT_INFO, "A", "Logging"};
		first.process = 1;
		GameReport second = first;
		second.process = 2;
		second.message = "Two\nlines";
		const GameReport before = {MPQDRAFT_REPORT_WARNING, "A", "Before"};
		GameReport own = {MPQDRAFT_REPORT_ERROR, "", "Own"};
		own.process = 2;

		QCOMPARE(formatGameReportLines({before, first}), std::vector<std::string>({"[warning] A: Before", "[info] A: Logging"}));
		QCOMPARE(formatGameReportLines({before, first, second, own}), std::vector<std::string>({"[warning] A: Before",
			"[info] A (process 1): Logging", "[info] A (process 2): Two\n    lines", "[error] Own"}));
		// Also when only a later process reported
		QCOMPARE(formatGameReportLines({second}), std::vector<std::string>({"[info] A (process 2): Two\n    lines"}));
	}

	// And so in the log the command line writes
	void theReportLogNamesTheProcessesWhenThereAreSeveral()
	{
		GameReport first = {MPQDRAFT_REPORT_INFO, "A", "One"};
		first.process = 1;
		GameReport second = first;
		second.process = 2;
		const QString path = inTemp("plugin-log.txt");
		QVERIFY(writeGameReportLog(path.toLocal8Bit().toStdString(), {first, second}));
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		QCOMPARE(file.readAll(), QByteArray("[info] A (process 1): One\r\n[info] A (process 2): One\r\n"));
	}

	void eachOfTheGamesProcessesReportsUnderItsOwnNumber()
	{
		qputenv("MPQDRAFT_TEST_REPORTS", "1");
		const std::string reportFile = inTemp("game-reports.txt").toLocal8Bit().toStdString();
		setReportFile(reportFile.c_str());
		const GameRun run = runGame("full", {"spawn", "open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")}, 0, 8000);
		QVERIFY(run.bFinished);

		QMap<unsigned int, int> perProcess;
		for (const GameReport& report : readGameReports(reportFile))
			perProcess[report.process]++;
		QCOMPARE(perProcess.keys(), QList<unsigned int>({1, 2}));
		QCOMPARE(perProcess[1], perProcess[2]);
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

	// For the wizard, which used to show none of them, and only the plugins', as
	// MPQDraft's own warnings are for its log
	void thePluginsWarningsAreDescribedOnTheirOwn()
	{
		const std::vector<GameReport> reports = {{MPQDRAFT_REPORT_WARNING, "A", "Old version"}, {MPQDRAFT_REPORT_ERROR, "A", "Broken"},
			{MPQDRAFT_REPORT_WARNING, "", "Careful"}, {MPQDRAFT_REPORT_INFO, "B", "Started"}, {MPQDRAFT_REPORT_WARNING, "B", "Skipped\ntwo"}};
		QCOMPARE(describePluginWarnings(reports), std::string("A: Old version\nB: Skipped\ntwo"));
		QCOMPARE(describePluginWarnings({reports[1], reports[2], reports[3]}), std::string());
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

	// The error window is waited for, rather than taken from the game not ending in
	// time, which a game slow to start, as when many tests run at once, also does
	void anOldStylePluginFailingStillGetsMPQDraftsError()
	{
		qputenv("MPQDRAFT_TEST_ABORT", "1");
		QString shown;
		whileGameRuns = [&shown]() {
			QElapsedTimer timer;
			timer.start();
			while (shown.isEmpty() && timer.elapsed() < DEFAULT_TIMEOUT_MS)
			{
				Sleep(100);
				shown = textsOfGameWindow("MPQDraft Error");
			}
		};
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin.dll")}, 0, 8000);
		whileGameRuns = nullptr;
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QVERIFY(!run.report.contains("open"));
		QVERIFY(run.bHung);
		if (shown.isEmpty())
			QSKIP("The game's error window can't be seen here, as without a desktop");
		QVERIFY2(shown.contains("TestPlugin.dll"), qPrintable(shown));
		QVERIFY2(shown.contains("could not be started"), qPrintable(shown));
	}


	void aProgramThatCannotBeStartedIsReportedWithTheError()
	{
		programOverride = inTemp("no-such-folder\\Game.exe");
		const GameRun run = runGameCollecting("full", {});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(run.result, PatchResult::Failed);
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

	// As Diablo II from 1.14. It's the program to patch that counts, whichever program starts it.
	QString gameWithStormBuiltIn() const
	{
		const QString path = inTemp("BuiltIn.exe");
		QFile game(path);
		if (!QFile::copy(besideTests("kernel/nostorm/DummyGame.exe"), path) || !game.open(QIODevice::Append))
			qFatal("Could not copy the dummy game");
		game.write("Blizzard_Storm .\\SOURCE\\SFILE.CPP");
		return path;
	}

	void aGameWithStormBuiltInIsNotStartedWithPatchMPQs()
	{
		programOverride = gameWithStormBuiltIn();
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGameCollecting("nostorm", {}, {mod}, {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bPatcherResult);
		QVERIFY(!run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 0);
		QVERIFY2(ownErrors(run).contains("built into its program"), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains("BuiltIn.exe"), qPrintable(ownErrors(run)));
	}

	void pluginsAloneWorkInAGameWithStormBuiltIn()
	{
		programOverride = gameWithStormBuiltIn();
		const GameRun run = runGameCollecting("nostorm", {}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
		QVERIFY2(run.bPatcherResult, qPrintable(ownErrors(run)));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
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
		QCOMPARE(run.result, PatchResult::StoppedByPlugin);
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
		QTest::addColumn<int>("shortest");
		QTest::addColumn<bool>("patched");
		QTest::newRow("for long enough") << 1 << true;
		QTest::newRow("for too short a time") << 60000 << false;
	}

	void aGameThatCannotNoteThatItWasPatchedIsJudgedByHowLongItRan()
	{
		QFETCH(int, shortest);
		QFETCH(bool, patched);
		shortestRunMs = (DWORD)shortest;

		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const std::string reportFile = startCollecting();
		QVERIFY(SetFileAttributesA(reportFile.c_str(), FILE_ATTRIBUTE_READONLY));
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod});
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
		const GameRun run = runGameCollecting("full", {"cwd"}, {mod});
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
		const GameRun run = runGameCollecting("full", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-base"));
		QVERIFY(!run.bPatcherResult);
		QVERIFY2(ownErrors(run).contains("shunt count of 1"), qPrintable(ownErrors(run)));
		QVERIFY2(ownErrors(run).contains("DummyGame.exe"), qPrintable(ownErrors(run)));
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

	// The game doesn't inherit the command line's handles, so it mustn't be
	// told to use them, nor anything else of how MPQDraft itself was started
	void theGameIsNotGivenTheStartersStartupInfo()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		qputenv("MPQDRAFT_TEST_REPORT", inTemp("report.txt").toLocal8Bit());
		QString output;
		runCommandLine("patch --target \"" + besideTests("kernel/full/DummyGame.exe") + "\" --mpq \"" + mod
			+ "\" --params \"open:" + writeBaseArchive() + " startupinfo\"", output);
		QCOMPARE(readReport().value("startupinfo"), QString("0"));
	}

	// The command the plugin SDK's guide gives, with the options it lists, and the sample plugin
	void theSDKGuidesCommandWorksWithTheSamplePlugin()
	{
		QString output;
		const int exitCode = runCommandLine("patch --target \"" + besideTests("kernel/full/DummyGame.exe") + "\" --plugin \"" + besideTests("SamplePlugin.dll")
			+ "\" --plugin-option filter=patch --plugin-option log_mpqs=no --plugin-option limit=all --plugin-log \"" + inTemp("plugin.log")
			+ "\" --params \"open:" + writeBaseArchive() + " read:patch.txt read:only-base.txt\"", output);
		QCOMPARE(exitCode, 0);
		QVERIFY2(output.contains("[info] File log (sample plugin): Logging the files the game opens, in: "), qPrintable(output));
		QVERIFY2(output.contains("[info] File log (sample plugin): Opened: patch.txt"), qPrintable(output));
		QVERIFY2(!output.contains("Opened: only-base.txt"), qPrintable(output));
		QVERIFY2(!output.contains("MPQ opened"), qPrintable(output));

		QFile log(inTemp("plugin.log"));
		QVERIFY(log.open(QIODevice::ReadOnly));
		QVERIFY(log.readAll().contains("Opened: patch.txt"));
	}
};

QTEST_GUILESS_MAIN(KernelReportsTests)
#include "tst_kernel_reports.moc"
