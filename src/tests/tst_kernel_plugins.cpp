/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_kernel_plugins.cpp : Plugins in the game: which processes they're in, what they're told, their
// settings, the debugger, and the interfaces they provide each other

#include "tests/kernel/kernelfixture.h"

class KernelPluginsTests : public KernelFixture
{
	Q_OBJECT

private slots:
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

		// The helper runs on until it's told to end, after the game has
		const QString goOn = inTemp("helper-goes-on");
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "startexe:" + inTemp("helper/Helper.exe"), "waitfor:" + goOn}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("startexe"), QString("1"));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QCOMPARE(readReport().count("finished"), 1);

		// The helper ends on its own, after the game
		QFile file(goOn);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.close();
		QTRY_COMPARE_WITH_TIMEOUT(readReport().count("finished"), 2, 10000);
	}

	// A launcher, though, is waited for, as it hasn't started the game yet
	void aLauncherKeepsMPQDraftWaiting()
	{
		gameName = "StarCraft.exe";
		launcherName = "DummyGame.exe";
		launcherSkipsGame = true;
		const GameRun run = runGame("full", {"sleep:1000"}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(run.bFinished);
		// The launcher had ended
		QCOMPARE(readReport().count("finished"), 1);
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
				const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(!run.bHung);
		QVERIFY(!run.bPatcherResult);
		QCOMPARE(run.result, PatchResult::StoppedByPlugin);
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

	// The game names its files in the system code page, and the plugin reports,
	// and is given its settings, in UTF-8, so it has to convert between them
	void theSamplePluginReportsAndFiltersNamesBeyondASCII()
	{
		const QString name = QString::fromUtf8("bl\xC3\xA5.txt");
		BOOL bUsedDefault = FALSE;
		char szName[64];
		if (!WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, (LPCWSTR)name.utf16(), -1, szName, sizeof(szName), NULL, &bUsedDefault) || bUsedDefault)
			QSKIP("The system code page has no \"\xC3\xA5\"");

		giveSettings("filter=\xC3\x85\nlog_mpqs=0\nlimit=all\n");
		const std::string reportFile = startCollecting();
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:" + name, "read:patch.txt"}, {}, {besideTests("SamplePlugin.dll")});
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(run.bFinished);
		const QStringList info = messagesOf(reports, MPQDRAFT_REPORT_INFO);
		QVERIFY2(info.mid(1) == QStringList({"Not found: " + name, "The game asked for 2 files, of which 1 matched"}), qPrintable(info.join('|')));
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

	// Some builds of the games have Storm as StormAE.dll, which "Storm.dll" names too
	void theSamplePluginWorksWithStormByAnotherName()
	{
		const std::string reportFile = startCollecting();
		const GameRun run = runGame("stormae", {"open:" + writeBaseArchive(), "read:patch.txt"}, {}, {besideTests("SamplePlugin.dll")});
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(run.bFinished);
		const QStringList info = messagesOf(reports, MPQDRAFT_REPORT_INFO);
		QVERIFY2(info.contains("Opened: patch.txt"), qPrintable(info.join('|')));
		QVERIFY(messagesOf(reports, MPQDRAFT_REPORT_WARNING).isEmpty());
	}

	void theSamplePluginSaysSoInAGameWithoutStorm()
	{
		const std::string reportFile = startCollecting();
		const GameRun run = runGame("nostorm", {}, {}, {besideTests("SamplePlugin.dll")});
		const std::vector<GameReport> reports = finishCollecting(reportFile);
		QVERIFY(run.bFinished);
		QCOMPARE(messagesOf(reports, MPQDRAFT_REPORT_WARNING), QStringList({"The game doesn't use Storm, so there are no files to log"}));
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

	// A file a plugin writes, given without a folder, is in the game's folder
	void anOutputSettingInTheGameIsInTheGamesFolder()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {},
			{besideTests("TestPlugin2.dll"), besideTests("TestPluginRelated.dll")});
		QVERIFY(run.bFinished);
		const QStringList settings = run.report.values("game.settings");
		QVERIFY2(settings.size() == 2, qPrintable(settings.join(" / ")));
		QVERIFY2(settings.filter("log=").size() == 1 && settings.filter("log=").first().endsWith("\\full\\related.log")
			&& QDir::isAbsolutePath(settings.filter("log=").first().mid(4)), qPrintable(settings.join(" / ")));
	}

	// A plugin may ship a DLL of its own beside it, which the game's folder doesn't have
	void aPluginsOwnDLLsAreFoundBesideIt()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("helped/TestPluginHelped.dll")}, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.helper"), QString("42"));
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
};

QTEST_GUILESS_MAIN(KernelPluginsTests)
#include "tst_kernel_plugins.moc"
