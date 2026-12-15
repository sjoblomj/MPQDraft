/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_patchwizard.cpp : Runs the patch wizard from its first page to a patched
// game, the dummy game of the kernel tests, without putting the wizard on
// screen. What a user would have entered is put in the wizard's saved settings,
// which are kept under a name of the tests' own and removed after each test.
// Message boxes are closed as they come up, and their text kept.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
// Before Qt's headers, as Qt's qresource.h uses the same include guard
#include "common/QResource.h"
#include <QtTest>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include "tests/testsettings.h"
#include <QTemporaryDir>
#include <QTimer>
#include "app/gui/patchwizard.h"
#include "app/gui/helpers/quicklaunchicon.h"
#include "app/gui/quicklaunchdialog.h"

class PatchWizardTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> dir;
	QTimer messageCloser;
	QStringList messagesShown;

	QString inTemp(const QString& name) const
	{
		return QDir::toNativeSeparators(dir->filePath(name));
	}

	static QString besideTests(const QString& name)
	{
		return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/" + name);
	}

	// An "MPQ" for the fake Storm, with one file
	QString writeArchive(const QString& name, const QString& contents) const
	{
		QFile file(inTemp(name));
		if (!file.open(QIODevice::WriteOnly) || file.write(("patch.txt=" + contents + "\n").toLocal8Bit()) < 0)
			qFatal("Could not create a test archive");
		return inTemp(name);
	}

	// What the user entered on the wizard's pages: the dummy game, picked by its
	// path, with these commands as its parameters, and these MPQs and plugins ticked
	void enter(const QString& commands, const QStringList& mpqs = {}, const QStringList& plugins = {}, const QString& program = QString()) const
	{
		AppSettings::PatchTargetPage target;
		target.currentTab = TargetSelectionPage::CustomTab;
		target.customTargetPath = program.isEmpty() ? besideTests("kernel/full/DummyGame.exe") : program;
		target.customParameters = commands;
		target.customExtendedRedir = false;
		AppSettings::setPatchTargetPage(target);
		QList<QPair<QString, bool>> mpqList, pluginList;
		for (const QString& mpq : mpqs)
			mpqList << qMakePair(mpq, true);
		for (const QString& plugin : plugins)
			pluginList << qMakePair(besideTests(plugin), true);
		seedMPQs(mpqList);
		seedPlugins(AppSettings::Wizard::Patch, pluginList);
	}

	// Goes through the pages to the last. Returns false if a page wouldn't let
	// the wizard past it. The wizard counts as shown, as when a user sees it,
	// but isn't put on screen.
	static bool goToTheLastPage(PatchWizard& wizard)
	{
		wizard.setAttribute(Qt::WA_DontShowOnScreen);
		wizard.show();
		wizard.restart();
		const QList<int> pages = wizard.pageIds();
		for (int i = 1; i < pages.size(); i++)
		{
			wizard.next();
			if (wizard.currentId() != pages[i])
				return false;
		}
		return true;
	}

	// What the dummy game and the test plugins reported under this name
	QStringList reported(const QString& key) const
	{
		QStringList values;
		QFile file(inTemp("report.txt"));
		if (file.open(QIODevice::ReadOnly | QIODevice::Text))
		{
			while (!file.atEnd())
			{
				const QString line = QString::fromLocal8Bit(file.readLine()).trimmed();
				if (line.startsWith(key + "="))
					values << line.mid(key.size() + 1);
			}
		}
		return values;
	}

	// A quick launch of the dummy game with these commands, MPQs, the first with the highest priority, and plugins
	static AppSettings::QuickLaunch quickLaunch(const QString& commands, const QStringList& mpqs = {}, const QStringList& plugins = {})
	{
		AppSettings::QuickLaunch launch;
		launch.name = "Mod";
		launch.program.name = "Dummy";
		launch.program.executablePath = besideTests("kernel/full/DummyGame.exe");
		launch.program.parameters = commands;
		launch.program.extendedRedir = false;
		launch.mpqs = mpqs;
		for (const QString& plugin : plugins)
		{
			AppSettings::PluginEntry entry;
			entry.path = besideTests(plugin);
			launch.plugins << entry;
		}
		return launch;
	}

	static void showFirstPage(PatchWizard& wizard)
	{
		wizard.setAttribute(Qt::WA_DontShowOnScreen);
		wizard.show();
	}

	static void clickQuickLaunch(PatchWizard& wizard)
	{
		QPushButton* button = wizard.findChild<QPushButton*>("quickLaunchButton");
		QVERIFY(button && button->isEnabled());
		button->click();
	}

	// Whether the game has started on its commands and not yet got to their end
	bool gameIsRunning() const
	{
		return !reported("cwd").isEmpty() && reported("finished").isEmpty();
	}

private slots:
	void initTestCase()
	{
		QCoreApplication::setOrganizationName("MPQDraftTests");
		QCoreApplication::setApplicationName("PatchWizardTests");
		// The wizard unpacks the patcher DLL as a temporary file, which are kept in a list
		QResourceInitialize();

		connect(&messageCloser, &QTimer::timeout, this, [this]() {
			if (QMessageBox* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
			{
				messagesShown << box->text();
				box->reject();
			}
		});
		messageCloser.start(20);
	}

	void cleanupTestCase()
	{
		DeleteTemporaryFiles();
		QResourceDestroy();
	}

	void init()
	{
		dir.reset(new QTemporaryDir());
		QVERIFY(dir->isValid());
		qputenv("MPQDRAFT_TEST_REPORT", inTemp("report.txt").toLocal8Bit());
		messagesShown.clear();
	}

	void cleanup()
	{
		QSettings().clear();
		qunsetenv("MPQDRAFT_TEST_REPORT");
		qunsetenv("MPQDRAFT_TEST_PREPARE");
		qunsetenv("MPQDRAFT_TEST_REPORTS");
		qunsetenv("MPQDRAFT_TEST_ABORT");
		qunsetenv("MPQDRAFT_TEST_NOT_READY");
		qunsetenv("MPQDRAFT_TEST_WARN");
		dir.reset();
	}

	// The game runs for longer than two seconds, as one that ends sooner is taken to have failed
	void theWizardStartsTheGameWithTheModAndThePlugins()
	{
		const QString base = writeArchive("base.mpq", "from-base");
		enter("cwd open:" + base + " read:patch.txt", {writeArchive("mod.mpq", "from-mod")}, {"TestPlugin2.dll"});
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();
		QCOMPARE(wizard.result(), (int)QDialog::Accepted);
		QCOMPARE(wizard.waitForGame(), QString());

		QCOMPARE(reported("finished"), QStringList({"1"}));
		QCOMPARE(reported("read.patch.txt"), QStringList({"from-mod"}));
		QCOMPARE(reported("plugin.initialized").size(), 1);
		QVERIFY2(messagesShown.isEmpty(), qPrintable(messagesShown.join(" | ")));
	}

	// Waiting returns once the game has ended, not before
	void waitingForTheGameLastsUntilItHasEnded()
	{
		enter("cwd");
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();
		QVERIFY(reported("finished").isEmpty());
		QCOMPARE(wizard.waitForGame(), QString());
		QCOMPARE(reported("finished"), QStringList({"1"}));
		// And there's nothing more to wait for
		QCOMPARE(wizard.waitForGame(), QString());
	}

	void withoutAGameThereIsNothingToWaitFor()
	{
		enter("cwd");
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		QCOMPARE(wizard.waitForGame(), QString());
		wizard.reject();
		QCOMPARE(wizard.waitForGame(), QString());
		QVERIFY(reported("cwd").isEmpty());
	}

	// Whether it was patched used to be guessed from how long it ran
	void aPatchedGameThatEndsAtOnceIsNoProblem()
	{
		const QString base = writeArchive("base.mpq", "from-base");
		enter("cwd open:" + base + " read:patch.txt", {writeArchive("mod.mpq", "from-mod")});
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();
		QCOMPARE(wizard.waitForGame(), QString());
		QCOMPARE(reported("read.patch.txt"), QStringList({"from-mod"}));
		QVERIFY2(messagesShown.isEmpty(), qPrintable(messagesShown.join(" | ")));
	}

	// What MPQDraft's own patcher found wrong in the game is told as it is, not as a plugin's problem
	void whyTheGameCouldNotBePatchedIsToldOfOnceItHasEnded()
	{
		enter("cwd", {writeArchive("mod.mpq", "from-mod")}, {}, besideTests("kernel/nostorm/DummyGame.exe"));
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();
		QCOMPARE(wizard.result(), (int)QDialog::Accepted);
		const QString problem = wizard.waitForGame();
		QVERIFY2(problem.contains("does not appear to use MPQs"), qPrintable(problem));
		QVERIFY2(!problem.contains("plugin"), qPrintable(problem));
		QVERIFY2(!problem.contains("MPQDraftPatcher failed"), qPrintable(problem));
		QVERIFY2(messagesShown.isEmpty(), qPrintable(messagesShown.join(" | ")));
	}

	// A new-style plugin that stops the game as it starts tells the user why itself
	void aGameStoppedByAPluginIsNotAlsoCalledAFailure()
	{
		qputenv("MPQDRAFT_TEST_ABORT", "1");
		enter("cwd", {}, {"TestPlugin2.dll"});
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();
		QCOMPARE(wizard.waitForGame(), QString());
		QVERIFY(reported("cwd").isEmpty());
	}

	// A file that isn't a program at all, here
	void whyTheGameCouldNotBeStartedIsShownAndTheWizardStaysOpen()
	{
		QFile notAProgram(inTemp("NotAGame.exe"));
		QVERIFY(notAProgram.open(QIODevice::WriteOnly));
		notAProgram.write("not a program");
		notAProgram.close();

		enter("cwd", {}, {"TestPlugin2.dll"}, inTemp("NotAGame.exe"));
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();

		QCOMPARE(messagesShown.size(), 1);
		QVERIFY2(messagesShown.first().contains("could not be started"), qPrintable(messagesShown.first()));
		QVERIFY2(messagesShown.first().contains(inTemp("NotAGame.exe")), qPrintable(messagesShown.first()));
		QVERIFY2(!messagesShown.first().contains("A plugin reported"), qPrintable(messagesShown.first()));
		QVERIFY(wizard.isVisible());
		QCOMPARE(wizard.waitForGame(), QString());
	}

	// The wizard is closed by then, so it's for whoever opened it to show
	void whatAPluginReportsInTheGameIsToldOfOnceItHasEnded()
	{
		qputenv("MPQDRAFT_TEST_REPORTS", "1");
		enter("cwd", {}, {"TestPlugin2.dll"});
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();
		QString warnings;
		const QString problem = wizard.waitForGame(&warnings);
		QVERIFY2(problem.contains("Missing file"), qPrintable(problem));
		QVERIFY2(messagesShown.isEmpty(), qPrintable(messagesShown.join(" | ")));
		// Its warnings too, which used to be seen only on the command line
		QVERIFY2(warnings.contains("Old version"), qPrintable(warnings));
		QVERIFY2(!warnings.contains("Started"), qPrintable(warnings));
		QVERIFY2(!problem.contains("Old version"), qPrintable(problem));
	}

	// The wizard's copy of the patcher DLL, one for each game started, is deleted once the game has ended
	void nothingIsLeftInTheTemporaryFolder()
	{
		const QByteArray oldTmp = qgetenv("TMP"), oldTemp = qgetenv("TEMP");
		QVERIFY(QDir().mkpath(inTemp("temp")));
		qputenv("TMP", inTemp("temp").toLocal8Bit());
		qputenv("TEMP", inTemp("temp").toLocal8Bit());

		enter("cwd", {}, {"TestPlugin2.dll"});
		{
			PatchWizard wizard;
			if (goToTheLastPage(wizard))
			{
				wizard.accept();
				wizard.waitForGame();
			}
		}
		const QStringList left = QDir(inTemp("temp")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
		qputenv("TMP", oldTmp);
		qputenv("TEMP", oldTemp);

		QCOMPARE(reported("finished"), QStringList({"1"}));
		QVERIFY2(left.isEmpty(), qPrintable(left.join(", ")));
	}

	// A wizard that goes away without anybody waiting waits itself, as the plugins it holds have to outlast the game
	void aWizardThatIsDestroyedWaitsForItsGame()
	{
		enter("cwd sleep:2500");
		{
			PatchWizard wizard;
			QVERIFY(goToTheLastPage(wizard));
			wizard.accept();
			QVERIFY(reported("finished").isEmpty());
		}
		QCOMPARE(reported("finished"), QStringList({"1"}));
	}

	// The wizard used to stay on screen, not responding, for as long as the game ran
	void theWizardIsOutOfTheWayAndNotStuckWhileTheGameRuns()
	{
		enter("cwd sleep:3000");
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		QVERIFY(wizard.isVisible());

		// Only a thread that's free gets to run this
		int timesFreeWhileRunning = 0;
		bool visibleWhileRunning = false;
		QTimer watcher;
		connect(&watcher, &QTimer::timeout, this, [&]() {
			if (gameIsRunning())
			{
				timesFreeWhileRunning++;
				visibleWhileRunning = visibleWhileRunning || wizard.isVisible();
			}
		});
		watcher.start(50);

		wizard.accept();
		QCOMPARE(wizard.waitForGame(), QString());
		watcher.stop();

		QVERIFY2(timesFreeWhileRunning >= 10, qPrintable(QString::number(timesFreeWhileRunning)));
		QVERIFY(!visibleWhileRunning);
	}

	// Plugins are promised MPQDraft's main thread
	void pluginsAreToldTheGameIsStartingOnTheWizardsThread()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "report");
		enter("cwd", {}, {"TestPlugin2.dll"});
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();
		QCOMPARE(wizard.waitForGame(), QString());

		QCOMPARE(reported("launch.thread"), QStringList({QString::number(GetCurrentThreadId())}));
	}

	// The plugins are asked whether they're ready before the game starts, not after
	void aPluginThatIsNotReadyStopsTheGameFromStarting()
	{
		qputenv("MPQDRAFT_TEST_NOT_READY", "1");
		enter("cwd", {}, {"TestPlugin2.dll"});
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();
		// Had the game been started, this waits for it
		QCOMPARE(wizard.waitForGame(), QString());

		QVERIFY(reported("cwd").isEmpty());
		QCOMPARE(messagesShown.size(), 1);
		QVERIFY2(messagesShown.first().contains("No file chosen"), qPrintable(messagesShown.first()));
		QVERIFY(wizard.isVisible());
		QCOMPARE(wizard.result(), (int)QDialog::Rejected);

		// And once it's ready, Launch starts the game
		qunsetenv("MPQDRAFT_TEST_NOT_READY");
		messagesShown.clear();
		wizard.accept();
		QCOMPARE(wizard.result(), (int)QDialog::Accepted);
		QCOMPARE(wizard.waitForGame(), QString());
		QCOMPARE(reported("finished"), QStringList({"1"}));
	}

	// Answering No to the plugins' warnings doesn't start the game, and they're asked once
	void answeringNoToThePluginsWarningsDoesNotStartTheGame()
	{
		qputenv("MPQDRAFT_TEST_WARN", "1");
		enter("cwd", {}, {"TestPlugin2.dll"});
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();
		QCOMPARE(wizard.waitForGame(), QString());

		QVERIFY(reported("cwd").isEmpty());
		QCOMPARE(messagesShown.size(), 1);
		QVERIFY2(messagesShown.first().contains("Untested game version"), qPrintable(messagesShown.first()));
		QCOMPARE(reported("ready.game").size(), 1);
		QVERIFY(wizard.isVisible());
	}

	// So that the user can change what's wrong and try again, with everything still as it was entered
	void theWizardStaysOpenWhenTheGameCannotBeStarted()
	{
		qputenv("MPQDRAFT_TEST_PREPARE", "fail");
		enter("cwd", {}, {"TestPlugin2.dll"});
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		wizard.accept();

		QVERIFY(reported("cwd").isEmpty());
		QCOMPARE(messagesShown.size(), 1);
		QVERIFY2(messagesShown.first().contains("Not prepared"), qPrintable(messagesShown.first()));
		QVERIFY(wizard.isVisible());
		QCOMPARE(wizard.result(), (int)QDialog::Rejected);
		QCOMPARE(wizard.waitForGame(), QString());
	}

	// With what it was saved with, in the same order, and nothing of what the pages remember, which stays as it was
	void aQuickLaunchStartsTheGameFromTheFirstPage()
	{
		const QString base = writeArchive("base.mpq", "from-base");
		const QString remembered = writeArchive("remembered.mpq", "from-remembered");
		enter("nothing", {remembered}, {"TestPluginDiablo.dll"});
		AppSettings::saveQuickLaunch(quickLaunch("cwd open:" + base + " read:patch.txt",
			{writeArchive("high.mpq", "from-high"), writeArchive("low.mpq", "from-low")}, {"TestPlugin2.dll"}));

		PatchWizard wizard;
		showFirstPage(wizard);
		clickQuickLaunch(wizard);
		QCOMPARE(wizard.result(), (int)QDialog::Accepted);
		QCOMPARE(wizard.waitForGame(), QString());

		QCOMPARE(reported("finished"), QStringList({"1"}));
		QCOMPARE(reported("read.patch.txt"), QStringList({"from-high"}));
		QCOMPARE(reported("plugin.initialized").size(), 1);
		QVERIFY2(messagesShown.isEmpty(), qPrintable(messagesShown.join(" | ")));

		QCOMPARE(AppSettings::patchTargetPage().customParameters, QString("nothing"));
		QCOMPARE(AppSettings::mpqPage().mpqs.size(), 1);
		QCOMPARE(AppSettings::mpqPage().mpqs[0].path, remembered);
		const QList<AppSettings::PluginEntry> plugins = AppSettings::pluginPage(AppSettings::Wizard::Patch).plugins;
		QCOMPARE(plugins.size(), 1);
		QCOMPARE(plugins[0].path, besideTests("TestPluginDiablo.dll"));
	}

	// What's chosen on the pages, saved on the last one, and launched back on the first, with the plugins loaded by both
	void whatTheLastPageAddsCanBeLaunchedOnTheFirst()
	{
		const QString base = writeArchive("base.mpq", "from-base");
		enter("cwd open:" + base + " read:patch.txt", {writeArchive("high.mpq", "from-high"), writeArchive("low.mpq", "from-low")}, {"TestPlugin2.dll"});
		PatchWizard wizard;
		QVERIFY(goToTheLastPage(wizard));
		QTimer::singleShot(0, &wizard, [&wizard]() {
			QuickLaunchDialog* dialog = wizard.findChild<QuickLaunchDialog*>();
			if (!dialog)
				return;
			dialog->findChild<QLineEdit*>("quickLaunchNameEdit")->setText("Saved");
			dialog->accept();
		});
		wizard.button(QWizard::CustomButton1)->click();
		QCOMPARE(AppSettings::quickLaunches().size(), 1);
		QCOMPARE(AppSettings::quickLaunches()[0].name, QString("Saved"));

		wizard.restart();
		clickQuickLaunch(wizard);
		QCOMPARE(wizard.result(), (int)QDialog::Accepted);
		QCOMPARE(wizard.waitForGame(), QString());
		QCOMPARE(reported("read.patch.txt"), QStringList({"from-high"}));
		QCOMPARE(reported("plugin.initialized").size(), 1);
		QVERIFY2(messagesShown.isEmpty(), qPrintable(messagesShown.join(" | ")));
	}

	void aQuickLaunchAsksThePluginsWhetherTheyAreReady()
	{
		qputenv("MPQDRAFT_TEST_NOT_READY", "1");
		AppSettings::saveQuickLaunch(quickLaunch("cwd", {}, {"TestPlugin2.dll"}));
		PatchWizard wizard;
		showFirstPage(wizard);
		clickQuickLaunch(wizard);
		QCOMPARE(wizard.waitForGame(), QString());
		QVERIFY(reported("cwd").isEmpty());
		QCOMPARE(messagesShown.size(), 1);
		QVERIFY2(messagesShown.first().contains("No file chosen"), qPrintable(messagesShown.first()));
		QVERIFY(wizard.isVisible());

		// And it can be tried again
		qunsetenv("MPQDRAFT_TEST_NOT_READY");
		clickQuickLaunch(wizard);
		QCOMPARE(wizard.result(), (int)QDialog::Accepted);
		QCOMPARE(wizard.waitForGame(), QString());
		QCOMPARE(reported("finished"), QStringList({"1"}));
	}

	// The game isn't started without a plugin it was saved with
	void aQuickLaunchNeedsAllItsPlugins_data()
	{
		QTest::addColumn<QString>("plugin");
		QTest::addColumn<bool>("crashed");
		QTest::newRow("not a plugin") << "ExitCloser" << false;
		QTest::newRow("for another game") << "TestPluginDiablo.dll" << false;
		QTest::newRow("crashed MPQDraft") << "TestPlugin2.dll" << true;
	}

	void aQuickLaunchNeedsAllItsPlugins()
	{
		QFETCH(QString, plugin);
		QFETCH(bool, crashed);
		AppSettings::QuickLaunch launch = quickLaunch("cwd", {}, {plugin});
		if (!plugin.endsWith(".dll"))
			launch.plugins[0].path = writeArchive("broken.qdp", "not a plugin");
		if (crashed)
			AppSettings::setCrashedPlugins({launch.plugins[0].path});
		// As StarCraft, as it's only another game than the plugin's if it's known
		if (plugin == "TestPluginDiablo.dll")
		{
			QVERIFY(QFile::copy(launch.program.executablePath, inTemp("StarCraft.exe")));
			launch.program.executablePath = inTemp("StarCraft.exe");
		}
		AppSettings::saveQuickLaunch(launch);

		PatchWizard wizard;
		showFirstPage(wizard);
		clickQuickLaunch(wizard);
		QCOMPARE(wizard.waitForGame(), QString());
		QVERIFY(reported("cwd").isEmpty());
		QCOMPARE(messagesShown.size(), 1);
		QVERIFY2(!messagesShown.first().contains("untick"), qPrintable(messagesShown.first()));
		QVERIFY(wizard.isVisible());
	}

	// A program without an icon of its own gets StarDraft's, and not Windows' for any program
	void aProgramsOwnIconIsUsedIfItHasOne()
	{
		const auto imageOf = [](const QString& program) {
			AppSettings::QuickLaunch launch;
			launch.program.executablePath = program;
			return quickLaunchIcon(launch).pixmap(32, 32).toImage();
		};
		const QImage starDraft = QIcon(":/icons/StarDraft.png").pixmap(32, 32).toImage();
		QVERIFY(!starDraft.isNull());
		QCOMPARE(imageOf(besideTests("kernel/full/DummyGame.exe")), starDraft);
		const QImage own = imageOf(besideTests("MPQDraft.exe"));
		QVERIFY(!own.isNull());
		QVERIFY(own != starDraft);
	}
};

QTEST_MAIN(PatchWizardTests)
#include "tst_patchwizard.moc"
