/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_kernel_processes.cpp : Starting the game: injection, starting without waiting, the section the
// patch is passed in, and what the patcher returns

#include "tests/kernel/kernelfixture.h"

class KernelProcessesTests : public KernelFixture
{
	Q_OBJECT

private slots:
	// --- Injection ----------------------------------------------------------

	// Security software flags memory that is both writable and executable
	void theInjectedLoaderLeavesNoWritableExecutableMemory()
	{
		const GameRun run = runGame("full", {"writableexec"}, {}, {}, 0, 8000);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("writableexec"), QString("0"));
	}

	// --- Starting a game without waiting for it -----------------------------

	// MPQDraft's wizard starts the game and then waits elsewhere, so its window isn't stuck while the game runs
	// The log that the user's MPQDRAFT_DEBUG_LOG turns on, written in the game, in the folder the request names
	void theGameWritesADebugLogWhenAskedTo()
	{
		QDir().mkpath(inTemp("logs"));
		debugLogFolder = inTemp("logs").toStdString();
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()});
		QVERIFY(run.bFinished);

		const QStringList logs = QDir(inTemp("logs")).entryList({"MPQDraft Patcher log - *.txt"}, QDir::Files);
		QVERIFY2(!logs.isEmpty(), qPrintable(QDir(inTemp("logs")).entryList().join(", ")));
		QFile log(QDir(inTemp("logs")).filePath(logs.first()));
		QVERIFY(log.open(QIODevice::ReadOnly));
		QVERIFY(log.readAll().contains("MPQDraftInitialize"));
	}

	void withoutAFolderTheGameWritesNoLog()
	{
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()});
		QVERIFY(run.bFinished);
		QCOMPARE(QDir(tempDir->path()).entryList({"*log - *.txt"}, QDir::Files), QStringList());
	}

	void aGameCanBeStartedWithoutWaitingForItToEnd()
	{
		startThenWait = true;
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod}, {besideTests("TestPlugin2.dll")});
		QCOMPARE(run.result, PatchResult::Patched);
		QVERIFY(run.bStarted);
		QVERIFY(!run.bFinishedWhenStarted);
		QVERIFY(run.bFinished);
		QVERIFY(run.bPatcherResult);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	void waitingForAGameThatEndsTooSoonCountsAsFailure()
	{
		startThenWait = true;
		shortestRunMs = 60000;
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
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()}, {}, {besideTests("TestPlugin2.dll")});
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
		QCOMPARE(run.result, PatchResult::StoppedByPlugin);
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

		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "sleep:1500"});
		QVERIFY(run.bFinished);
		QVERIFY2(readReport().contains("finished"), "The patcher returned before the game had ended");
	}

	// --- The patcher's result -----------------------------------------------

	// A very short run is taken to mean that something went wrong in the game,
	// when there's no report file to say whether it was patched: by default,
	// one that ended within two seconds
	void aGameEndingWithinTwoSecondsCountsAsFailure()
	{
		shortestRunMs = 0;
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()});
		QVERIFY(run.bFinished);
		QVERIFY(!run.bPatcherResult);
	}

	void aGameRunningLongerCountsAsSuccess()
	{
		shortestRunMs = 0;
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "sleep:2500"});
		QVERIFY(run.bFinished);
		QVERIFY(run.bPatcherResult);
	}

	// The request can say how long is too short, which the tests use so as not to keep the game running
	void aGameEndingSoonerThanTheRequestSaysCountsAsFailure()
	{
		shortestRunMs = 60000;
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "sleep:500"});
		QVERIFY(run.bFinished);
		QVERIFY(!run.bPatcherResult);
	}

	void aGameRunningAsLongAsTheRequestSaysCountsAsSuccess()
	{
		shortestRunMs = 1;
		const GameRun run = runGame("full", {"open:" + writeBaseArchive()});
		QVERIFY(run.bFinished);
		QVERIFY(run.bPatcherResult);
	}

	// The game counts as the target however its path was written, as long as
	// it's the same file: here through a folder and "..", and by its short name
	void theTargetIsFoundByItsFileNotItsPath_data()
	{
		QTest::addColumn<QString>("path");
		QTest::newRow("through ..") << besideTests("kernel/full/../full/DummyGame.exe");
		char szShort[MAX_PATH] = "";
		const QString full = besideTests("kernel/full/DummyGame.exe");
		if (GetShortPathNameA(full.toLocal8Bit().constData(), szShort, sizeof(szShort)) && QString::fromLocal8Bit(szShort) != full)
			QTest::newRow("short name") << QString::fromLocal8Bit(szShort);
	}

	void theTargetIsFoundByItsFileNotItsPath()
	{
		QFETCH(QString, path);
		programOverride = path;
		const QString mod = writeArchive("mod.mpq", {{"patch.txt", "from-mod"}});
		const GameRun run = runGame("full", {"open:" + writeBaseArchive(), "read:patch.txt"}, {mod});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
	}
};

QTEST_GUILESS_MAIN(KernelProcessesTests)
#include "tst_kernel_processes.moc"
