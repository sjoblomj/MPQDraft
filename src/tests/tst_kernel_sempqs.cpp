/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_kernel_sempqs.cpp : SEMPQs, made and run as players run them

#include "tests/kernel/kernelfixture.h"

class KernelSEMPQsTests : public KernelFixture
{
	Q_OBJECT

private slots:
	void aSEMPQAppliesItsMPQ()
	{
		const QString mod = writeSEMPQMod();
		adjustSEMPQ = [&](SEMPQCreationParams& params) { params.mpqPath = mod.toStdString(); };
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive(), "read:patch.txt", "read:only-base.txt"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
		QCOMPARE(run.value("read.only-base.txt"), QString("base-only"));
		QCOMPARE(run.dwExitCode, (DWORD)0);
	}

	// A script that starts the SEMPQ can tell that it didn't patch the game
	void aSEMPQThatDidNotPatchTheGameEndsWithAnError()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "silentfail");
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
		QVERIFY(!run.bHung);
		QVERIFY(!run.bFinished);
		QVERIFY2(run.sempqMessage.contains("Stopped the game"), qPrintable(run.sempqMessage));
		QCOMPARE(run.dwExitCode, (DWORD)1);
	}

	// AxeGraft's tests read the SEMPQ's message from Wine's debug channel, and
	// ended it with a timeout, as nothing could close its message box
	void aSEMPQWritesWhatItWouldShowToTheFileItsToldOf()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "silentfail");
		qputenv("MPQDRAFT_SEMPQ_MESSAGES", inTemp("messages.txt").toLocal8Bit());
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
		QVERIFY(!run.bHung);
		QCOMPARE(run.sempqMessage, QString());
		QCOMPARE(run.dwExitCode, (DWORD)1);

		QFile file(inTemp("messages.txt"));
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QString messages = QString::fromUtf8(file.readAll());
		QVERIFY2(messages.contains("Stopped the game"), qPrintable(messages));
		QVERIFY2(messages.endsWith("\r\n\r\n"), qPrintable(messages));
	}

	// So a script can tell this run's messages from an earlier one's
	void aSEMPQThatPatchesTheGameLeavesTheFileEmpty()
	{
		QFile earlier(inTemp("messages.txt"));
		QVERIFY(earlier.open(QIODevice::WriteOnly));
		earlier.write("From an earlier run\r\n");
		earlier.close();

		qputenv("MPQDRAFT_SEMPQ_MESSAGES", inTemp("messages.txt").toLocal8Bit());
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()});
		QVERIFY(run.bFinished);
		QCOMPARE(run.dwExitCode, (DWORD)0);
		QVERIFY(QFile::exists(inTemp("messages.txt")));
		QCOMPARE(QFileInfo(inTemp("messages.txt")).size(), 0);
	}

	// Also for what the SEMPQ finds wrong before it starts the game
	void aSEMPQWritesThatItCantFindItsProgram()
	{
		adjustSEMPQ = [](SEMPQCreationParams& params) { params.target.programPath = "Z:\\nowhere\\Missing.exe"; };
		qputenv("MPQDRAFT_SEMPQ_MESSAGES", inTemp("messages.txt").toLocal8Bit());
		const GameRun run = runSEMPQ({});
		QVERIFY(!run.bHung);
		QCOMPARE(run.sempqMessage, QString());
		QCOMPARE(run.dwExitCode, (DWORD)1);

		QFile file(inTemp("messages.txt"));
		QVERIFY(file.open(QIODevice::ReadOnly));
		QCOMPARE(QString::fromUtf8(file.readAll()), QString("Unable to locate the target to patch.\r\n\r\n"));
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
		QStringList commands = {"open:" + writeBaseArchive(), "read:patch.txt"};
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
		const GameRun run = runSEMPQ({"cwd"});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("cwd").toLower(), besideTests("kernel/full").toLower());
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

	// A SEMPQ for a launcher, such as Diablo II's, keeps the game's file name,
	// as it can be made where the game isn't. Where the player has no game
	// beside the launcher, the launcher is patched itself, as MPQDraft does.
	void aSEMPQPatchesALauncherWithoutItsGameItself()
	{
		copyGameTo("game");
		QVERIFY(QFile::rename(inTemp("game/DummyGame.exe"), inTemp("game/Diablo II.exe")));
		const QString mod = writeSEMPQMod();
		adjustSEMPQ = [&](SEMPQCreationParams& params) {
			params.mpqPath = mod.toStdString();
			params.target.programPath = inTemp("game/Diablo II.exe").toStdString();
			params.target.targetFileName = "Game.exe";
		};
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive(), "read:patch.txt"});
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("read.patch.txt"), QString("from-mod"));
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
		const GameRun run = runSEMPQ({"spawn", "open:" + writeBaseArchive()}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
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
			run = runSEMPQ({"open:" + writeBaseArchive()}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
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
				+ "\" --params \"open:" + base.toStdString() + " read:patch.txt\"";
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
		const GameRun run = runSEMPQ({"spawnexe:" + inTemp("d2/Game.exe"), "open:" + writeBaseArchive()},
			{module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
		QVERIFY(run.bFinished);
		QCOMPARE(run.value("spawnexe"), QString("1"));
		QCOMPARE(run.report.count("plugin.initialized"), 1);
		QCOMPARE(run.value("game.target"), QString("Game.exe"));
		QCOMPARE(run.value("game.depth"), QString("1"));
	}

	// The registry value is the program itself, so there are no file names
	void aSEMPQFindsAProgramByItsFullPathInTheRegistry()
	{
		QVERIFY(setTestRegistryValue(HKEY_CURRENT_USER, besideTests("kernel/full/DummyGame.exe")));
		adjustSEMPQ = [](SEMPQCreationParams& params) {
			findProgramInRegistry(params);
			params.target.valueIsFullPath = true;
		};
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()});
		QVERIFY(run.bFinished);
	}

	void aSEMPQFindsAProgramByItsFolderInTheRegistry()
	{
		QVERIFY(setTestRegistryValue(HKEY_CURRENT_USER, besideTests("kernel/full")));
		adjustSEMPQ = [](SEMPQCreationParams& params) {
			findProgramInRegistry(params);
			params.target.spawnFileName = params.target.targetFileName = "DummyGame.exe";
		};
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()});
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
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()});
		QVERIFY(run.bFinished);
	}

	// Its player may have another version of the game than whoever made it
	void aSEMPQAsksItsPluginsAboutTheGamesProgram()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "ask");
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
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
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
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
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()}, {module(0x51440001, 0, besideTests("TestPlugin2.dll"), TRUE)});
		QVERIFY(!run.bHung);
		QVERIFY(run.bFinished);
		QCOMPARE(run.report.count("plugin.initialized"), 1);
	}

	// So that a plugin's DLL finds DLLs of its own beside it, and files keep their extensions
	void aSEMPQUnpacksAPluginsFilesUnderTheirNames()
	{
		const GameRun run = runSEMPQ({"open:" + writeBaseArchive()}, {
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
};

QTEST_GUILESS_MAIN(KernelSEMPQsTests)
#include "tst_kernel_sempqs.moc"
