/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_kernel_mpqs.cpp : The patch MPQs and their priority, archives inside archives, the Storms
// the games have, and what plugins are told of the open MPQs

#include "tests/kernel/kernelfixture.h"

class KernelMPQsTests : public KernelFixture
{
	Q_OBJECT

private slots:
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

	// As Diablo 1.00 and Hellfire do, whose Storms refuse to open a file without an archive
	void extendedRedirectionWorksWithAStormThatNeedsAnArchive()
	{
		qputenv("MPQDRAFT_TEST_STORM_NEEDS_ARCHIVE", "1");
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "readfrom:patch.txt", "readfrom:only-base.txt"},
			{mod}, {}, MPQD_EXTENDED_REDIR);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("readfrom.patch.txt"), QString("from-mod"));
		QCOMPARE(run.value("readfrom.only-base.txt"), QString("base-only"));
	}

	void withoutExtendedRedirectionASpecificArchiveIsRespected()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "readfrom:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("readfrom.patch.txt"), QString("from-base"));
	}


	// --- Archives inside archives -------------------------------------------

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

	// Diablo's Storm exports its functions by name, with other ordinals than later ones
	void aModLoadsWithDiablosStorm()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("diablo", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}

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

	// MpqFileLister could hook StormAE.dll as "Storm.dll", but not find it to
	// call its functions, so it couldn't tell which MPQ a file came from
	void aPluginFindsStormAEByTheNameStorm()
	{
		const GameRun run = runGame("stormae", {"open:" + writeBaseArchive(), "exit"}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("game.storm"), QString("StormAE.dll"));
	}

	void aPluginFindsStorm()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "exit"}, {}, {besideTests("TestPlugin2.dll")});
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("game.storm"), QString("Storm.dll"));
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

	// A plugin that imports Storm brings it in, so the patch MPQs are open as it
	// starts, and its own calls to Storm go through MPQDraft
	void patchMPQsAreLoadedWhenAPluginBringsStormIn()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGameCollecting("latestorm", {}, {mod}, {besideTests("kernel/latestorm/TestPluginStorm.dll")});
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("plugin.storm.open"), QString("1"));
		QCOMPARE(run.value("plugin.storm.read"), QString("from-mod"));
		QVERIFY2(ownErrors(run).isEmpty(), qPrintable(ownErrors(run)));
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
			QString("opened:file:1000:base.mpq:-=from-base|opened:file:1000:other.mpq:-=from-other"
				"|closing:file:1000:other.mpq:-=from-other|closed:file:1000:other.mpq:-=invalid"));
	}

	void thePatchMPQsClosingWithTheGamesLastAreToldAfterIt()
	{
		const GameRun run = runWatchingMPQs({"open:" + writeBaseArchive(), "close"}, writeMod());
		QVERIFY(!run.bHung);
		QCOMPARE(run.value("plugin.mpqchanges"),
			QString("opened:file:1000:base.mpq:-=from-base|closing:file:1000:base.mpq:-=from-base|closing:patch:10000:mod.mpq:0=from-mod"
				"|closed:file:1000:base.mpq:-=invalid|closed:patch:10000:mod.mpq:0=invalid"));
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
			QString("opened:file:1000:base.mpq:-=from-base|closing:file:1000:base.mpq:-=from-base|closing:patch:10000:mod.mpq:0=from-mod"
				"|closed:file:1000:base.mpq:-=invalid|closed:patch:10000:mod.mpq:0=invalid"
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

	// --- Storm variants -----------------------------------------------------

	void aStormWithoutTheOptionalFunctionsWorks()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("minimal", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod}, {}, MPQD_EXTENDED_REDIR);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}
};

QTEST_GUILESS_MAIN(KernelMPQsTests)
#include "tst_kernel_mpqs.moc"
