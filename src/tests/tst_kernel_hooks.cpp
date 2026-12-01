/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_kernel_hooks.cpp : The functions MPQDraft and plugins hook: windows, GetProcAddress, exit

#include "tests/kernel/kernelfixture.h"

class KernelHooksTests : public KernelFixture
{
	Q_OBJECT

private slots:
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

	// As Windows' own GetProcAddress, which only finds a name in its own case
	void aKernel32NameInAnotherCaseIsNotFound()
	{
		const GameRun run = runGame("full", {"proc:kernel32:loadlibrarya", "proc:kernel32:EXITPROCESS"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("proc.kernel32.loadlibrarya"), QString("null"));
		QCOMPARE(run.value("proc.kernel32.EXITPROCESS"), QString("null"));
	}

	// A function MPQDraft hooks is ours however it's looked up, by its ordinal too
	void aHookedKernel32FunctionIsTheSameByOrdinalAsByName()
	{
		const GameRun run = runGame("full", {"kernelordinal:LoadLibraryA"}, {}, {}, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("kernelordinal.LoadLibraryA"), QString("same"));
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
		for (const char* ordinal : {"281", "292", "293", "300"})
			QCOMPARE(run.value(QString("proc.storm.#") + ordinal), QString("found"));
	}

	void aStormArchiveOpenedThroughGetProcAddressLoadsThePatchMPQs()
	{
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"openvia:" + writeBaseArchive(), "read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("openvia"), QString("1"));
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}
};

QTEST_GUILESS_MAIN(KernelHooksTests)
#include "tst_kernel_hooks.moc"
