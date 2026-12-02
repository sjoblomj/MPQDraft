/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_sempqwizard.cpp : Runs the SEMPQ wizard from its first page to a finished
// SEMPQ, without showing it. What a user would have entered is put in the
// wizard's saved settings, which are kept under a name of the tests' own and
// removed after each test. Message boxes are closed as they come up, and their
// text kept.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
// Before Qt's headers, as Qt's qresource.h uses the same include guard
#include "common/QResource.h"
#include <QtTest>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QSettings>
#include "tests/testsettings.h"
#include <QTemporaryDir>
#include <QTimer>
#include "app/gui/sempqwizard.h"
#include "app/gui/pluginpage.h"
#include "sempq/SEMPQCreator.h"
#include "app/gui/helpers/writablefolder.h"

class SEMPQWizardTests : public QObject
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

	QString writeFile(const QString& name, const QByteArray& contents) const
	{
		QFile file(inTemp(name));
		if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size())
			qFatal("Could not create a test file");
		return inTemp(name);
	}

	static QByteArray readFile(const QString& path)
	{
		QFile file(path);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(unreadable)");
	}

	// The creator only checks an MPQ's size
	static QByteArray mpqContents()
	{
		return QByteArray("MPQ\x1a") + QByteArray(200, 'm');
	}

	// What the user entered on the wizard's pages: a SEMPQ named Mod, saved as
	// mod.exe, for a program picked by its path, with these plugins ticked
	void enter(const QString& mpqPath, const QStringList& plugins = {}) const
	{
		AppSettings::SEMPQSettingsPage basics;
		basics.sempqName = "Mod";
		basics.mpqPath = mpqPath;
		basics.outputPath = inTemp("mod.exe");
		AppSettings::setSEMPQSettingsPage(basics);
		AppSettings::SEMPQTargetPage target;
		target.currentTab = SEMPQTargetPage::CustomTargetTab;
		target.customTargetPath = "C:\\Game\\Game.exe";
		AppSettings::setSEMPQTargetPage(target);
		QList<QPair<QString, bool>> pluginList;
		for (const QString& plugin : plugins)
			pluginList << qMakePair(besideTests(plugin), true);
		seedPlugins(AppSettings::Wizard::SEMPQ, pluginList);
	}

	// Goes through the pages to the last, where the SEMPQ is made, and waits
	// until that's over. Returns false if a page wouldn't let the wizard past
	// it, or the SEMPQ took too long.
	static bool runToTheEnd(SEMPQWizard& wizard)
	{
		wizard.restart();
		const QList<int> pages = wizard.pageIds();
		for (int i = 1; i < pages.size(); i++)
		{
			wizard.next();
			if (wizard.currentId() != pages[i])
				return false;
		}

		QElapsedTimer timer;
		timer.start();
		while (!wizard.currentPage()->isComplete() && timer.elapsed() < 30000)
			QTest::qWait(20);
		return wizard.currentPage()->isComplete();
	}

	// What the test plugins reported under this name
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

private slots:
	void initTestCase()
	{
		QCoreApplication::setOrganizationName("MPQDraftTests");
		QCoreApplication::setApplicationName("SEMPQWizardTests");
		// The SEMPQ creator keeps a list of temporary files, as MPQDraft does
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
		qunsetenv("MPQDRAFT_TEST_MODULES_THREAD");
		dir.reset();
	}

	void theWizardMakesASEMPQOfWhatWasEntered()
	{
		enter(writeFile("mod.mpq", mpqContents()));
		SEMPQWizard wizard;
		QVERIFY(runToTheEnd(wizard));
		QVERIFY2(messagesShown.isEmpty(), qPrintable(messagesShown.join(" | ")));

		QVERIFY(isSEMPQFile(inTemp("mod.exe").toStdString()));
		QVERIFY(readFile(inTemp("mod.exe")).endsWith(mpqContents()));
	}

	// Once the SEMPQ is being made, the pages before can't be gone back to
	void theSEMPQCantBeGoneBackFrom()
	{
		enter(writeFile("mod.mpq", mpqContents()));
		SEMPQWizard wizard;
		QVERIFY(runToTheEnd(wizard));
		QVERIFY(!wizard.button(QWizard::BackButton)->isEnabled());
	}

	// Windows wouldn't run the SEMPQ under such a name
	void theSettingsPageWontGoOnWithAnOutputThatDoesNotEndInExe_data()
	{
		QTest::addColumn<QString>("outputName");
		QTest::addColumn<bool>("isComplete");
		QTest::newRow("exe") << "mod.exe" << true;
		QTest::newRow("no extension") << "mod" << false;
		QTest::newRow("another extension") << "mod.mpq2" << false;
	}

	void theSettingsPageWontGoOnWithAnOutputThatDoesNotEndInExe()
	{
		QFETCH(QString, outputName);
		QFETCH(bool, isComplete);

		enter(writeFile("mod.mpq", mpqContents()));
		AppSettings::SEMPQSettingsPage basics = AppSettings::sempqSettingsPage();
		basics.outputPath = inTemp(outputName);
		AppSettings::setSEMPQSettingsPage(basics);

		SEMPQWizard wizard;
		wizard.restart();
		SEMPQSettingsPage* settingsPage = wizard.findChild<SEMPQSettingsPage*>();
		QVERIFY(settingsPage);
		for (int i = 0; i < wizard.pageIds().size() && wizard.currentPage() != settingsPage; i++)
			wizard.next();
		QCOMPARE(wizard.currentPage(), (QWizardPage*)settingsPage);
		QCOMPARE(settingsPage->isComplete(), isComplete);
	}

	// Windows sets the read-only flag on folders such as Desktop to mark them as
	// customised, and still lets files be made in them
	void theWizardSavesInAFolderMarkedReadOnly()
	{
		const QString folder = inTemp("Desktop");
		QVERIFY(QDir().mkdir(folder));
		QVERIFY(SetFileAttributesW((LPCWSTR)folder.utf16(), FILE_ATTRIBUTE_READONLY));
		const QString output = QDir::toNativeSeparators(folder + "/mod.exe");

		enter(writeFile("mod.mpq", mpqContents()));
		AppSettings::SEMPQSettingsPage basics = AppSettings::sempqSettingsPage();
		basics.outputPath = output;
		AppSettings::setSEMPQSettingsPage(basics);

		SEMPQWizard wizard;
		const bool finished = runToTheEnd(wizard);
		SetFileAttributesW((LPCWSTR)folder.utf16(), FILE_ATTRIBUTE_NORMAL);
		QVERIFY(finished);
		QVERIFY2(messagesShown.isEmpty(), qPrintable(messagesShown.join(" | ")));
		QVERIFY(isSEMPQFile(output.toStdString()));
	}

	void filesCanOnlyBeMadeInARealFolder()
	{
		QVERIFY(canCreateFilesIn(dir->path()));
		QVERIFY(!canCreateFilesIn(writeFile("file.txt", "x")));
		QVERIFY(!canCreateFilesIn(inTemp("missing")));
		QCOMPARE(QDir(dir->path()).entryList(QDir::Files), QStringList({"file.txt"}));
	}

	void theWizardPutsTheTickedPluginsInTheSEMPQ()
	{
		enter(writeFile("mod.mpq", mpqContents()), {"TestPlugin.dll", "TestPlugin2.dll"});
		SEMPQWizard wizard;
		QVERIFY(runToTheEnd(wizard));
		QVERIFY2(messagesShown.isEmpty(), qPrintable(messagesShown.join(" | ")));

		const QByteArray sempq = readFile(inTemp("mod.exe"));
		QVERIFY(sempq.endsWith(mpqContents()));
		QVERIFY(sempq.contains(readFile(besideTests("TestPlugin.dll"))));
		QVERIFY(sempq.contains(readFile(besideTests("TestPlugin2.dll"))));
	}

	// A plugin is the author's own code, which expects the thread that MPQDraft's
	// windows are on, as it may show windows of its own
	void pluginsAreOnlyAskedForTheirModulesOnTheWizardsThread()
	{
		qputenv("MPQDRAFT_TEST_MODULES_THREAD", "1");
		enter(writeFile("mod.mpq", mpqContents()), {"TestPlugin.dll", "TestPlugin2.dll"});
		SEMPQWizard wizard;
		QVERIFY(runToTheEnd(wizard));
		QVERIFY(isSEMPQFile(inTemp("mod.exe").toStdString()));

		QStringList threads = reported("modules.thread");
		QVERIFY(!threads.isEmpty());
		threads.removeDuplicates();
		QCOMPARE(threads, QStringList({QString::number(GetCurrentThreadId())}));
	}

	// Nothing of the wizard's is left for the worker thread to read
	void theWorkerThreadIsGivenEverythingItNeeds()
	{
		enter(writeFile("mod.mpq", mpqContents()), {"TestPlugin2.dll"});
		SEMPQWizard wizard;
		wizard.restart();
		for (int i = 1; i < wizard.pageIds().size() - 1; i++)
			wizard.next();

		SEMPQCreationParams params;
		QString errorMessage;
		QVERIFY2(wizard.buildCreationParams(params, errorMessage), qPrintable(errorMessage));
		QCOMPARE(QString::fromLocal8Bit(params.outputPath.c_str()), inTemp("mod.exe"));
		QCOMPARE(QString::fromLocal8Bit(params.mpqPath.c_str()), inTemp("mod.mpq"));
		QCOMPARE(params.sempqName, std::string("Mod"));
		QCOMPARE(params.target.programPath, std::string("C:\\Game\\Game.exe"));
		QVERIFY(!params.pluginModules.empty());
		QCOMPARE(QString::fromLocal8Bit(params.pluginModules[0].szModuleFileName), besideTests("TestPlugin2.dll"));
	}

	void theWorkerWritesTheSEMPQOnAThreadOfItsOwn()
	{
		SEMPQCreationParams params;
		params.outputPath = inTemp("mod.exe").toStdString();
		params.sempqName = "Mod";
		params.mpqPath = writeFile("mod.mpq", mpqContents()).toStdString();
		params.target.useRegistry = false;
		params.target.valueIsFullPath = false;
		params.target.programPath = "C:\\Game\\Game.exe";
		params.target.shuntCount = 0;
		params.target.flags = 0;

		SEMPQCreationWorker worker(params);
		bool bSucceeded = false;
		Qt::HANDLE completedOn = nullptr;
		// A direct connection runs on the thread the signal is sent from
		connect(&worker, &SEMPQCreationWorker::creationComplete, &worker, [&](bool success, const QString&) {
			bSucceeded = success;
			completedOn = QThread::currentThreadId();
		}, Qt::DirectConnection);
		worker.start();
		QVERIFY(worker.wait(30000));

		QVERIFY(bSucceeded);
		QVERIFY(completedOn != nullptr);
		QVERIFY(completedOn != QThread::currentThreadId());
		QVERIFY(isSEMPQFile(inTemp("mod.exe").toStdString()));
	}

	void aCancelledWorkerMakesNoSEMPQ()
	{
		SEMPQCreationParams params;
		params.outputPath = inTemp("mod.exe").toStdString();
		params.sempqName = "Mod";
		params.mpqPath = writeFile("mod.mpq", mpqContents()).toStdString();
		params.target.useRegistry = false;
		params.target.valueIsFullPath = false;
		params.target.programPath = "C:\\Game\\Game.exe";
		params.target.shuntCount = 0;
		params.target.flags = 0;

		SEMPQCreationWorker worker(params);
		bool bSucceeded = true;
		QString message;
		connect(&worker, &SEMPQCreationWorker::creationComplete, &worker, [&](bool success, const QString& text) {
			bSucceeded = success;
			message = text;
		}, Qt::DirectConnection);
		worker.requestCancellation();
		worker.start();
		QVERIFY(worker.wait(30000));

		QVERIFY(!bSucceeded);
		QVERIFY2(message.contains("cancelled"), qPrintable(message));
		QVERIFY(!QFile::exists(inTemp("mod.exe")));
	}

	// What's wrong with the parameters is found before the page that makes the
	// SEMPQ, which can't be gone back from, so the user can still put it right
	void parametersTheSEMPQCantBeMadeWithKeepTheWizardOnThePluginPage_data()
	{
		QTest::addColumn<int>("problem");
		QTest::addColumn<QString>("messageHas");
		QTest::newRow("parameters too long") << 0 << "too long";
		QTest::newRow("no spawning with a shunt count") << 1 << "shunt";
	}

	void parametersTheSEMPQCantBeMadeWithKeepTheWizardOnThePluginPage()
	{
		QFETCH(int, problem);
		QFETCH(QString, messageHas);

		enter(writeFile("mod.mpq", mpqContents()));
		AppSettings::SEMPQTargetPage target = AppSettings::sempqTargetPage();
		if (problem == 0)
			target.customTargetParameters = QString(1000, 'x');
		else if (problem == 1)
		{
			target.customTargetShuntCount = 1;
			target.customTargetNoSpawning = true;
		}
		AppSettings::setSEMPQTargetPage(target);

		SEMPQWizard wizard;
		PluginPage* pluginPage = wizard.findChild<PluginPage*>();
		QVERIFY(pluginPage);
		QVERIFY(!runToTheEnd(wizard));
		QCOMPARE(wizard.currentPage(), (QWizardPage*)pluginPage);
		QCOMPARE(messagesShown.size(), 1);
		QVERIFY2(messagesShown.first().contains(messageHas), qPrintable(messagesShown.first()));
		QVERIFY(!QFile::exists(inTemp("mod.exe")));
	}

	void aSEMPQThatCannotBeMadeSaysWhy()
	{
		enter(writeFile("mod.mpq", "too small"));
		SEMPQWizard wizard;
		QVERIFY(runToTheEnd(wizard));

		QCOMPARE(messagesShown.size(), 1);
		QVERIFY2(messagesShown.first().contains("too small"), qPrintable(messagesShown.first()));
		QVERIFY(!QFile::exists(inTemp("mod.exe")));
	}
};

QTEST_MAIN(SEMPQWizardTests)
#include "tst_sempqwizard.moc"
