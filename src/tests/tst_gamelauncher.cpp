/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Tests of GameLauncher, which MPQDraft's wizard, its command line and SEMPQs
// start games with, with the kernel tests' dummy game

#include <windows.h>
// Before Qt, whose qresource.h has the same include guard
#include "common/QResource.h"
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>
#include <string>
#include "core/GameLauncher.h"
#include "core/GameReports.h"
#include "core/PatcherFlags.h"

class GameLauncherTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;

	static std::string besideTests(const QString& relativePath)
	{
		return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/" + relativePath).toLocal8Bit().toStdString();
	}

	std::string inTemp(const QString& name) const
	{
		return QDir::toNativeSeparators(tempDir->path() + "/" + name).toLocal8Bit().toStdString();
	}

	// The dummy game, which opens its own archive and so gets the MPQs loaded
	GameLaunch dummyGame(const QString& extraCommand = QString()) const
	{
		QFile archive(QString::fromLocal8Bit(inTemp("base.mpq").c_str()));
		if (!archive.open(QIODevice::WriteOnly | QIODevice::Text))
			qFatal("Could not create a test archive");
		archive.write("patch.txt=from-base\n");
		archive.close();

		GameLaunch launch;
		launch.patcherDLLPath = AnsiPath(besideTests("MPQDraftDLL.dll"));
		launch.programPath = AnsiPath(besideTests("kernel/full/DummyGame.exe"));
		launch.startFolder = AnsiPath(QDir::toNativeSeparators(tempDir->path()).toLocal8Bit().toStdString());
		launch.parameters = "\"open:" + inTemp("base.mpq") + "\"";
		if (!extraCommand.isEmpty())
			launch.parameters += " \"" + extraCommand.toStdString() + "\"";
		return launch;
	}

	// A copy of the patcher DLL that the launcher may delete
	std::string copyOfPatcher() const
	{
		const std::string copy = inTemp("patcher-copy.dll");
		if (!CopyFileA(besideTests("MPQDraftDLL.dll").c_str(), copy.c_str(), FALSE))
			qFatal("Could not copy the patcher DLL");
		return copy;
	}

	static QString problemOf(const GameLauncher& launcher)
	{
		return QString::fromUtf8(describeLaunchProblem(launcher.outcome(), launcher.reports()).c_str());
	}

private slots:
	// The report file is made in the run's folder for temporary files, as MPQDraft makes it
	void initTestCase()
	{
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
		qputenv("MPQDRAFT_TEST_REPORT", inTemp("report.txt").c_str());
	}

	void cleanup()
	{
		qunsetenv("MPQDRAFT_TEST_REPORT");
		qunsetenv("MPQDRAFT_TEST_PREPARE");
		tempDir.reset();
	}

	void aGameIsStartedAndWaitedFor()
	{
		GameLauncher launcher(dummyGame());
		QCOMPARE(launcher.outcome(), LaunchOutcome::NotStarted);
		QVERIFY2(launcher.start(), qPrintable(problemOf(launcher)));
		QCOMPARE(launcher.outcome(), LaunchOutcome::Running);
		launcher.wait();
		QCOMPARE(launcher.outcome(), LaunchOutcome::Patched);
		QVERIFY(launcher.succeeded());
		QVERIFY(launcher.reports().empty());
		QCOMPARE(problemOf(launcher), QString());

		// The game ran, patched, and finished its commands
		QFile report(QString::fromLocal8Bit(inTemp("report.txt").c_str()));
		QVERIFY(report.open(QIODevice::ReadOnly));
		QVERIFY(report.readAll().contains("finished"));
	}

	// However it was chosen, and in a SEMPQ too, as they're all started here
	void lordsOfMagicGetsItsOwnParameters()
	{
		const QDir games(QString::fromLocal8Bit(besideTests("kernel/full").c_str()));
		for (const QString& name : games.entryList(QDir::Files))
			QVERIFY(QFile::copy(games.filePath(name), tempDir->filePath(name == "DummyGame.exe" ? "LOMSE.exe" : name)));

		GameLaunch launch = dummyGame("commandline");
		launch.programPath = AnsiPath(inTemp("LOMSE.exe"));
		const QString given = QString::fromLocal8Bit(launch.parameters.c_str());
		GameLauncher launcher(launch);
		QVERIFY2(launcher.start(), qPrintable(problemOf(launcher)));
		launcher.wait();
		QVERIFY2(launcher.succeeded(), qPrintable(problemOf(launcher)));

		QFile report(QString::fromLocal8Bit(inTemp("report.txt").c_str()));
		QVERIFY(report.open(QIODevice::ReadOnly));
		const QString contents = QString::fromLocal8Bit(report.readAll());
		QVERIFY2(contents.contains("LOMSE.exe\" /* " + given), qPrintable(contents));
	}

	// As the wizard does, on a thread of its own
	void waitingCanBeOnAnotherThread()
	{
		GameLauncher launcher(dummyGame());
		QVERIFY2(launcher.start(), qPrintable(problemOf(launcher)));
		QScopedPointer<QThread> waiter(QThread::create([&]() { launcher.wait(); }));
		waiter->start();
		QVERIFY(waiter->wait(30000));
		QCOMPARE(launcher.outcome(), LaunchOutcome::Patched);
	}

	// The wizard's and the command line's copy of the patcher is deleted once it's done with,
	// whether the game was started or not
	void aCopyOfThePatcherIsDeletedAfterwards()
	{
		GameLaunch launch = dummyGame();
		launch.patcherDLLPath = AnsiPath(copyOfPatcher());
		launch.deletePatcherDLL = true;
		{
			GameLauncher launcher(launch);
			QVERIFY2(launcher.start(), qPrintable(problemOf(launcher)));
			launcher.wait();
			QVERIFY(launcher.succeeded());
		}
		QVERIFY(!QFile::exists(QString::fromLocal8Bit(launch.patcherDLLPath.c_str())));

		launch.patcherDLLPath = AnsiPath(copyOfPatcher());
		launch.programPath = AnsiPath(inTemp("Missing.exe"));
		{
			GameLauncher launcher(launch);
			QVERIFY(!launcher.start());
		}
		QVERIFY(!QFile::exists(QString::fromLocal8Bit(launch.patcherDLLPath.c_str())));
	}

	// The SEMPQ's copy is in its own folder, which it deletes itself
	void thePatcherIsKeptUnlessItsACopy()
	{
		GameLaunch launch = dummyGame();
		launch.patcherDLLPath = AnsiPath(copyOfPatcher());
		{
			GameLauncher launcher(launch);
			QVERIFY(launcher.start());
		}
		QVERIFY(QFile::exists(QString::fromLocal8Bit(launch.patcherDLLPath.c_str())));
	}

	// A launcher that goes away with the game running waits for it, as the wizard's does
	void aRunningGameIsWaitedForAtTheEnd()
	{
		{
			GameLauncher launcher(dummyGame("sleep:500"));
			QVERIFY(launcher.start());
		}
		QFile report(QString::fromLocal8Bit(inTemp("report.txt").c_str()));
		QVERIFY(report.open(QIODevice::ReadOnly));
		QVERIFY(report.readAll().contains("finished"));
	}

	void aProgramThatCannotBeStartedIsNamed()
	{
		GameLaunch launch = dummyGame();
		launch.programPath = AnsiPath(inTemp("Missing.exe"));
		GameLauncher launcher(launch);
		QVERIFY(!launcher.start());
		QCOMPARE(launcher.outcome(), LaunchOutcome::Failed);
		const QString problem = problemOf(launcher);
		QVERIFY2(problem.contains("Missing.exe"), qPrintable(problem));
		// It's MPQDraft's own error, without a plugin's name
		QCOMPARE((int)launcher.reports().size(), 1);
		QVERIFY(launcher.reports()[0].plugin.empty());
		// Nothing happens on waiting for a game that never started
		launcher.wait();
		QCOMPARE(launcher.outcome(), LaunchOutcome::Failed);
	}

	// Antivirus software may have taken it away since it was written
	void aPatcherThatCannotBeLoadedIsSaidToBe()
	{
		GameLaunch launch = dummyGame();
		launch.patcherDLLPath = AnsiPath(inTemp("Missing.dll"));
		GameLauncher launcher(launch);
		QVERIFY(!launcher.start());
		QCOMPARE(launcher.outcome(), LaunchOutcome::Failed);
		const QString problem = problemOf(launcher);
		QVERIFY2(problem.contains("patcher could not be loaded"), qPrintable(problem));
		QVERIFY2(problem.contains("Missing.dll"), qPrintable(problem));
	}

	// A DLL without the patcher's functions, such as one from another version
	void aDLLThatIsNotThePatcherIsSaidToBeAnother()
	{
		GameLaunch launch = dummyGame();
		launch.patcherDLLPath = AnsiPath(besideTests("TestPlugin2.dll"));
		GameLauncher launcher(launch);
		QVERIFY(!launcher.start());
		QVERIFY2(problemOf(launcher).contains("another version"), qPrintable(problemOf(launcher)));
	}

	// Checked before anything is loaded
	void aPathThatIsTooLongIsRefused()
	{
		GameLaunch launch = dummyGame();
		launch.mpqs.push_back(AnsiPath(std::string(MAX_PATH + 10, 'x')));
		GameLauncher launcher(launch);
		QVERIFY(!launcher.start());
		QVERIFY2(problemOf(launcher).contains("too long"), qPrintable(problemOf(launcher)));
	}

	// The patcher's own checks are reported the same way
	void aRequestThePatcherRefusesIsSaidWhy()
	{
		GameLaunch launch = dummyGame();
		launch.flags = MPQD_NO_SPAWNING;
		launch.shuntCount = 1;
		GameLauncher launcher(launch);
		QVERIFY(!launcher.start());
		QCOMPARE(launcher.outcome(), LaunchOutcome::Failed);
		QVERIFY2(problemOf(launcher).contains("shunt count"), qPrintable(problemOf(launcher)));
	}

	// The plugin has told the user why, and its error is shown under a heading of its own
	void aPluginThatStopsTheGameFromStartingIsSaidToHave()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "fail");
		GameLaunch launch = dummyGame();
		MPQDRAFTPLUGINMODULE module = {};
		module.dwComponentID = 0x51440001;
		module.bExecute = TRUE;
		strncpy(module.szModuleFileName, besideTests("TestPlugin2.dll").c_str(), sizeof(module.szModuleFileName) - 1);
		launch.modules.push_back(module);

		GameLauncher launcher(launch);
		QVERIFY(!launcher.start());
		QCOMPARE(launcher.outcome(), LaunchOutcome::StoppedByPlugin);
		const QString problem = problemOf(launcher);
		QVERIFY2(problem.startsWith("A plugin stopped the game from starting:"), qPrintable(problem));
		QVERIFY2(problem.contains("Not prepared"), qPrintable(problem));
	}

	// --- What the user is told -----------------------------------------------

	void aFailureWithoutReportsIsStillSaidToBeOne()
	{
		QCOMPARE(describeLaunchProblem(LaunchOutcome::Failed, {}), std::string("The patch was unsuccessful."));
		QCOMPARE(describeLaunchProblem(LaunchOutcome::StoppedByPlugin, {}), std::string());
		QCOMPARE(describeLaunchProblem(LaunchOutcome::Patched, {}), std::string());
	}

	void ownErrorsComeBeforeThePluginsUnderTheirHeading()
	{
		GameReport own = {MPQDRAFT_REPORT_ERROR, "", "The game crashed."};
		GameReport plugin = {MPQDRAFT_REPORT_ERROR, "Plugin", "Broken"};
		GameReport warning = {MPQDRAFT_REPORT_WARNING, "Plugin", "Only a warning"};
		QCOMPARE(describeLaunchProblem(LaunchOutcome::Failed, {plugin, own, warning}),
			std::string("The game crashed.\n\nA plugin reported a problem in the game:\n\nPlugin: Broken"));
		// A patched game whose plugins reported errors still shows them
		QCOMPARE(describeLaunchProblem(LaunchOutcome::Patched, {plugin}), std::string("A plugin reported a problem in the game:\n\nPlugin: Broken"));

		LaunchProblemTexts texts;
		texts.pluginReported = "Ett tillägg:\n\n";
		QCOMPARE(describeLaunchProblem(LaunchOutcome::Patched, {plugin}, texts), std::string("Ett tillägg:\n\nPlugin: Broken"));
	}
};

QTEST_GUILESS_MAIN(GameLauncherTests)
#include "tst_gamelauncher.moc"
