/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_pluginpage.cpp : Tests the plugin page both wizards share, in a wizard of
// its own. Its settings are kept under a name of the tests' own, and removed
// after each test.

#include <QtTest>
#include <QApplication>
#include <QAbstractButton>
#include <QSettings>
#include "tests/testpe.h"
#include "tests/testsettings.h"
#include <QWizard>
#include <QLabel>
#include <QListWidget>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QMessageBox>
#include <QTimer>
#include <QSignalSpy>
#include <QPushButton>
#include <windows.h>
#include "app/gui/pluginpage.h"
#include "app/gui/helpers/pluginitemdelegate.h"

class PluginPageTests : public QObject
{
	Q_OBJECT

private:
	// A wizard with only the plugin page, titled as the translations title them
	struct Wizard
	{
		QWizard wizard;
		PluginPage* page;

		Wizard(PluginPage::Mode mode, const QString& title)
		{
			wizard.setWindowTitle(title);
			page = new PluginPage(mode, &wizard);
			wizard.addPage(page);
			wizard.restart();
		}
	};

	static QListWidget* list(const Wizard& w)
	{
		return w.page->findChild<QListWidget*>();
	}

	// Shows the wizard without its window on the screen. Windows only has a
	// window drawn where no other covers it, which a test can't count on.
	static void showWizard(Wizard& w)
	{
		w.wizard.setAttribute(Qt::WA_DontShowOnScreen);
		w.wizard.show();
		QCoreApplication::processEvents();
	}

	static QString besideTests(const QString& name)
	{
		return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/" + name);
	}

	// The text of the last message box closed by closeMessageBoxes
	QString shownMessage;

	// Closes each message box the page shows from now on, as the user would,
	// keeping its text in shownMessage
	void closeMessageBoxes()
	{
		shownMessage.clear();
		QTimer* timer = new QTimer(this);
		connect(timer, &QTimer::timeout, this, [this, timer]() {
			if (QMessageBox* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
				shownMessage = box->text();
				box->reject();
			}
			if (!QApplication::activeModalWidget() && !shownMessage.isEmpty())
				timer->deleteLater();
		});
		timer->start(50);
	}

	static bool isLoaded(const char* lpszName)
	{
		return GetModuleHandleA(lpszName) != NULL;
	}

	// Leaves the mark MPQDraft makes while it loads a plugin, as if it had
	// crashed then
	static void crashWhileLoading(const QString& name)
	{
		AppSettings::setLoadingPlugin(besideTests(name));
	}

private slots:
	void initTestCase()
	{
		QCoreApplication::setOrganizationName("MPQDraftTests");
		QCoreApplication::setApplicationName("PluginPageTests");
	}

	void cleanup()
	{
		QSettings().clear();
	}

	// "Launch" used to depend on the English title
	void thePatchWizardLaunchesInEveryLanguage_data()
	{
		QTest::addColumn<QString>("title");
		QTest::newRow("English") << "MPQDraft Patch Wizard";
		QTest::newRow("Swedish") << QString::fromUtf8("MPQDraft patchningsguide");
		QTest::newRow("Korean") << QString::fromUtf8("MPQDraft \xED\x8C\xA8\xEC\xB9\x98 \xEB\xA7\x88\xEB\xB2\x95\xEC\x82\xAC");
		QTest::newRow("Chinese") << QString::fromUtf8("MPQDraft \xE8\xA1\xA5\xE4\xB8\x81\xE5\x90\x91\xE5\xAF\xBC");
	}

	void thePatchWizardLaunchesInEveryLanguage()
	{
		QFETCH(QString, title);
		Wizard w(PluginPage::Mode::Patch, title);
		QCOMPARE(w.wizard.button(QWizard::FinishButton)->text(), QString("&Launch"));
	}

	// Making the SEMPQ can't be gone back from, so the page is a commit page
	void theSEMPQWizardCreatesInEveryLanguage()
	{
		Wizard w(PluginPage::Mode::SEMPQ, QString::fromUtf8("MPQDraft \xE8\xA1\xA5\xE4\xB8\x81"));
		QVERIFY(w.page->isCommitPage());
		QCOMPARE(w.page->buttonText(QWizard::CommitButton), QString("Create &SEMPQ"));
	}

	// The wizard's own buttons used to be changed, and put back when the page was left
	void thePageLeavesTheWizardsButtonsAsTheyAre()
	{
		for (PluginPage::Mode mode : {PluginPage::Mode::Patch, PluginPage::Mode::SEMPQ})
		{
			QWizard wizard;
			const QString next = wizard.buttonText(QWizard::NextButton);
			const QString finish = wizard.buttonText(QWizard::FinishButton);
			PluginPage* page = new PluginPage(mode, &wizard);
			wizard.addPage(page);
			wizard.restart();
			QCOMPARE(wizard.buttonText(QWizard::NextButton), next);
			QCOMPARE(wizard.buttonText(QWizard::FinishButton), finish);
		}
	}

	// Each wizard keeps its own list of plugins
	void eachModeKeepsItsOwnSettings()
	{
		seedPlugins(AppSettings::Wizard::SEMPQ, {{besideTests("TestPlugin2.dll"), true}});

		Wizard sempq(PluginPage::Mode::SEMPQ, "Anything");
		QCOMPARE(list(sempq)->count(), 1);
		Wizard patch(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(patch)->count(), 0);
	}

	// Seeds the patch wizard's list with these plugins, ticked
	static void rememberPlugins(const QStringList& names)
	{
		QList<QPair<QString, bool>> plugins;
		for (const QString& name : names)
			plugins << qMakePair(besideTests(name), true);
		seedPlugins(AppSettings::Wizard::Patch, plugins);
	}

	// An item's height in a list of the given width
	static int rowHeight(QListWidget* list, int row, int width)
	{
		list->resize(width, 300);
		list->doItemsLayout();
		return list->visualItemRect(list->item(row)).height();
	}

	// The colour of most of an item's icon
	static QColor iconColour(const QListWidgetItem* item)
	{
		const QImage image = item->icon().pixmap(64, 64).toImage();
		QMap<QRgb, int> count;
		QRgb most = 0;
		for (int y = 0; y < image.height(); ++y)
			for (int x = 0; x < image.width(); ++x)
				if (qAlpha(image.pixel(x, y)) == 255 && ++count[image.pixel(x, y)] > count.value(most))
					most = image.pixel(x, y);
		return QColor(most);
	}

	// The version and file name, so that two versions of a plugin can be told
	// apart. An old-style plugin has no version, author or description.
	void pluginsAreListedWithWhatTheySayAboutThemselves()
	{
		rememberPlugins({"TestPlugin.dll", "TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(w)->count(), 2);
		QCOMPARE(list(w)->item(0)->text(), QString("Test plugin (TestPlugin.dll)"));
		QCOMPARE(list(w)->item(1)->text(), QString("Test plugin 2 2.0 (TestPlugin2.dll)\nBy MPQDraft\nA plugin for the unit tests"));
	}

	// Only the name, not the version and file name after it
	void aPluginsNameIsBold()
	{
		rememberPlugins({"TestPlugin.dll", "TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(w)->item(0)->data(PluginItemDelegate::BoldLengthRole).toInt(), QString("Test plugin").length());
		QCOMPARE(list(w)->item(1)->data(PluginItemDelegate::BoldLengthRole).toInt(), QString("Test plugin 2").length());
	}

	void aRowHasRoomForAllItsLines()
	{
		rememberPlugins({"TestPlugin.dll", "TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		const int line = list(w)->fontMetrics().height();
		QVERIFY(rowHeight(list(w), 1, 600) >= 3 * line);
		QVERIFY(rowHeight(list(w), 1, 600) > rowHeight(list(w), 0, 600));
		// Lines too long for the list are wrapped
		QVERIFY(rowHeight(list(w), 1, 180) >= rowHeight(list(w), 1, 600) + line);
	}

	// The box is where the user sees it, also in a row of several lines
	void aPluginIsTickedByClickingItsBox()
	{
		rememberPlugins({"TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		showWizard(w);
		QListWidgetItem* item = list(w)->item(0);
		QCOMPARE(item->checkState(), Qt::Checked);
		const QRect row = list(w)->visualItemRect(item);
		QTest::mouseClick(list(w)->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(row.left() + 9, row.center().y()));
		QCOMPARE(item->checkState(), Qt::Unchecked);
	}

	// Green for the new interface, also if the plugin has the old one as well, and brown for the old
	void thePluginsIconShowsItsInterface()
	{
		rememberPlugins({"TestPlugin.dll", "TestPlugin2.dll", "TestPluginBoth.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		const QColor old = iconColour(list(w)->item(0));
		QVERIFY2(old.red() > old.green() && old.green() > old.blue(), qPrintable(old.name()));
		for (int i : {1, 2}) {
			const QColor colour = iconColour(list(w)->item(i));
			QVERIFY2(colour.green() > colour.red() && colour.green() > colour.blue(), qPrintable(colour.name()));
		}
	}

	// The rest is in the row itself
	void aPluginsPathIsItsTooltip()
	{
		rememberPlugins({"TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(w)->item(0)->toolTip(), "<qt>" + besideTests("TestPlugin2.dll").toHtmlEscaped() + "</qt>");
	}

	// --- Plugins for other games ---------------------------------------------

	// TestPluginDiablo's description says it's for Diablo II only
	void pluginsForOtherGamesCantBeTicked()
	{
		rememberPlugins({"TestPluginDiablo.dll", "TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		std::string game = "starcraft";
		w.page->setReadinessInput([&game]() { PluginManager::ReadinessInput input; input.game = game; return input; });
		w.page->initializePage();

		QListWidgetItem* diablo = list(w)->item(0);
		QCOMPARE(diablo->checkState(), Qt::Unchecked);
		QVERIFY(!(diablo->flags() & Qt::ItemIsUserCheckable));
		QVERIFY2(diablo->text().contains("Diablo II"), qPrintable(diablo->text()));
		// It can still be selected, to be removed
		QVERIFY(diablo->flags() & Qt::ItemIsEnabled);
		QCOMPARE(list(w)->item(1)->checkState(), Qt::Checked);
		QCOMPARE((int)w.page->selection().tickedPaths().size(), 1);

		// The tick comes back with the game
		game = "d2";
		w.page->initializePage();
		QCOMPARE(diablo->checkState(), Qt::Checked);
		QVERIFY(diablo->flags() & Qt::ItemIsUserCheckable);
		QCOMPARE(diablo->text().section('\n', 0, 0), QString("Test plugin for Diablo II (TestPluginDiablo.dll)"));
		QCOMPARE((int)w.page->selection().tickedPaths().size(), 2);
	}

	// Whether any of an item's text is drawn in red
	static bool hasRedText(QListWidget* list, int row)
	{
		const QImage image = list->viewport()->grab(list->visualItemRect(list->item(row))).toImage();
		for (int y = 0; y < image.height(); ++y)
			for (int x = 0; x < image.width(); ++x)
			{
				const QColor colour = image.pixelColor(x, y);
				if (colour.red() > 200 && colour.green() < 80 && colour.blue() < 80)
					return true;
			}
		return false;
	}

	// Only the reason is, not the plugin's name
	void whyAPluginCantBeUsedIsInRed()
	{
		rememberPlugins({"TestPluginDiablo.dll", "TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		std::string game = "starcraft";
		w.page->setReadinessInput([&game]() { PluginManager::ReadinessInput input; input.game = game; return input; });
		w.page->initializePage();
		w.wizard.resize(1200, 900);
		showWizard(w);

		const QListWidgetItem* diablo = list(w)->item(0);
		const int start = diablo->data(PluginItemDelegate::RedStartRole).toInt();
		const int length = diablo->data(PluginItemDelegate::RedLengthRole).toInt();
		QCOMPARE(diablo->text().mid(start, length), QString("only for Diablo II"));
		QVERIFY(hasRedText(list(w), 0));
		QVERIFY(!hasRedText(list(w), 1));

		game = "d2";
		w.page->initializePage();
		QCOMPARE(diablo->data(PluginItemDelegate::RedLengthRole).toInt(), 0);
		QVERIFY(!hasRedText(list(w), 0));
	}

	void selectedPluginsAreGivenInTheOrderListed()
	{
		rememberPlugins({"TestPluginOutput.dll", "TestPlugin.dll", "TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->initializePage();

		QStringList names;
		for (const std::string& path : w.page->selection().tickedPaths())
			names << QFileInfo(QString::fromStdString(path).replace('\\', '/')).fileName();
		QCOMPARE(names, QStringList({"TestPluginOutput.dll", "TestPlugin.dll", "TestPlugin2.dll"}));
		QVERIFY(w.page->isComplete());
	}

	// The user ticked it, so it stays ticked for when the game changes back
	void aPluginForAnotherGameKeepsItsTickInTheSettings()
	{
		rememberPlugins({"TestPluginDiablo.dll", "TestPlugin2.dll"});
		{
			Wizard w(PluginPage::Mode::Patch, "Anything");
			w.page->setReadinessInput([]() { PluginManager::ReadinessInput input; input.game = "starcraft"; return input; });
			w.page->initializePage();
			QCOMPARE(list(w)->item(0)->checkState(), Qt::Unchecked);
			// Which saves the list
			list(w)->item(1)->setCheckState(Qt::Unchecked);
		}
		Wizard w(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(w)->item(0)->checkState(), Qt::Checked);
	}

	// Old-style plugins are loaded when they're added, so they're asked
	void pluginsThatRefuseTheProgramCantBeTicked()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		rememberPlugins({"TestPlugin.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->setReadinessInput([]() { PluginManager::ReadinessInput input; input.targetPath = "C:\\Games\\StarCraft.exe"; return input; });
		w.page->initializePage();
		qunsetenv("MPQDRAFT_TEST_CANT_PATCH");
		QCOMPARE(list(w)->item(0)->checkState(), Qt::Unchecked);
		QVERIFY(!(list(w)->item(0)->flags() & Qt::ItemIsUserCheckable));
	}

	// New-style plugins are only asked once they're used, as that's when
	// they're run. The page used to run them as it opened, if they were
	// ticked, and when they were ticked.
	void aNewStylePluginRefusingTheProgramIsUntickedWhenUsed()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		rememberPlugins({"TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->setReadinessInput([]() { PluginManager::ReadinessInput input; input.targetPath = "C:\\Games\\StarCraft.exe"; return input; });
		w.page->initializePage();
		QListWidgetItem* item = list(w)->item(0);
		QCOMPARE(item->checkState(), Qt::Checked);

		closeMessageBoxes();
		const bool bWentOn = w.page->validatePage();
		qunsetenv("MPQDRAFT_TEST_CANT_PATCH");
		QVERIFY(!bWentOn);
		QCOMPARE(item->checkState(), Qt::Unchecked);
		QVERIFY(!(item->flags() & Qt::ItemIsUserCheckable));
		QVERIFY2(shownMessage.contains("Test plugin 2"), qPrintable(shownMessage));
		// The plugin's own reason, which used to be shown only by SEMPQs
		QVERIFY2(shownMessage.contains("Wrong game version"), qPrintable(shownMessage));
		QVERIFY2(item->toolTip().contains("Wrong game version"), qPrintable(item->toolTip()));
	}

	// It isn't kept loaded to be asked again, but what it said is remembered
	void aNewStylePluginThatRefusedTheProgramStaysUnticked()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		rememberPlugins({"TestPlugin2.dll", "TestPlugin2MSVC.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		std::string program = "C:\\Games\\StarCraft.exe";
		w.page->setReadinessInput([&program]() { PluginManager::ReadinessInput input; input.targetPath = program; return input; });
		w.page->initializePage();
		list(w)->item(1)->setCheckState(Qt::Unchecked);
		closeMessageBoxes();
		const bool bWentOn = w.page->validatePage();
		qunsetenv("MPQDRAFT_TEST_CANT_PATCH");
		QVERIFY(!bWentOn);

		// Which has the page look again at what can be used
		list(w)->item(1)->setCheckState(Qt::Checked);
		QListWidgetItem* item = list(w)->item(0);
		QCOMPARE(item->checkState(), Qt::Unchecked);
		QVERIFY(!(item->flags() & Qt::ItemIsUserCheckable));
		QVERIFY2(item->toolTip().contains("Wrong game version"), qPrintable(item->toolTip()));

		// It may accept another program
		program = "C:\\Games\\Other.exe";
		list(w)->item(1)->setCheckState(Qt::Unchecked);
		QCOMPARE(item->checkState(), Qt::Checked);
		program = "C:\\Games\\StarCraft.exe";
		list(w)->item(1)->setCheckState(Qt::Checked);
		QCOMPARE(item->checkState(), Qt::Unchecked);

		// Or this one, if the game or the plugin has changed by the time the page is shown again
		w.page->initializePage();
		QCOMPARE(item->checkState(), Qt::Checked);
	}

	// So that its file can be replaced while the page is open, such as by its
	// author. Wine lets a loaded DLL's file be written over, which crashed MPQDraft.
	void aNewStylePluginIsOnlyLoadedWhileItsAsked()
	{
		rememberPlugins({"TestPlugin.dll", "TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->initializePage();
		QVERIFY(!isLoaded("TestPlugin2.dll"));

		QVERIFY(w.page->validatePage());
		QVERIFY(!isLoaded("TestPlugin2.dll"));
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QString error;
		QVERIFY2(w.page->selection().modules(modules, error), qPrintable(error));
		QVERIFY(!modules.empty());

		// Asked again, as the selection has changed
		list(w)->item(0)->setCheckState(Qt::Unchecked);
		QVERIFY2(w.page->selection().modules(modules, error), qPrintable(error));
		QVERIFY(!isLoaded("TestPlugin2.dll"));

		// Old-style plugins are promised to stay loaded
		QVERIFY(isLoaded("TestPlugin.dll"));
	}

	// Also if it can't be used
	void aNewStylePluginThatIsRefusedIsUnloaded()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		rememberPlugins({"TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->setReadinessInput([]() { PluginManager::ReadinessInput input; input.targetPath = "C:\\Games\\StarCraft.exe"; return input; });
		w.page->initializePage();
		closeMessageBoxes();
		const bool bWentOn = w.page->validatePage();
		qunsetenv("MPQDRAFT_TEST_CANT_PATCH");
		QVERIFY(!bWentOn);
		QVERIFY(!isLoaded("TestPlugin2.dll"));
	}

	// Players may have another version of the game, which may not be installed here
	void theSEMPQWizardOnlyChecksTheGames()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		seedPlugins(AppSettings::Wizard::SEMPQ, {{besideTests("TestPlugin.dll"), true}});
		Wizard w(PluginPage::Mode::SEMPQ, "Anything");
		w.page->setReadinessInput([]() { PluginManager::ReadinessInput input; input.targetPath = "C:\\Games\\StarCraft.exe"; return input; });
		w.page->initializePage();
		qunsetenv("MPQDRAFT_TEST_CANT_PATCH");
		QCOMPARE(list(w)->item(0)->checkState(), Qt::Checked);
	}

	// --- Plugins that can't be loaded -----------------------------------------

	static QStringList rememberedPluginPaths()
	{
		QStringList paths;
		for (const AppSettings::PluginEntry& entry : AppSettings::pluginPage(AppSettings::Wizard::Patch).plugins)
			paths << entry.path;
		return paths;
	}

	static bool rememberedTick(int i)
	{
		const QList<AppSettings::PluginEntry> plugins = AppSettings::pluginPage(AppSettings::Wizard::Patch).plugins;
		return i < plugins.size() && plugins[i].checked;
	}

	// It may load next time, such as once a file it needs is back
	void aPluginThatFailsToLoadKeepsItsTick()
	{
		QTemporaryDir dir;
		const QString broken = QDir::toNativeSeparators(dir.filePath("Broken.dll"));
		QFile file(broken);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("Not a DLL");
		file.close();

		seedPlugins(AppSettings::Wizard::Patch, {{broken, true}, {besideTests("TestPlugin2.dll"), true}});

		Wizard w(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(w)->count(), 2);
		QCOMPARE((int)w.page->selection().tickedPaths().size(), 1);
		list(w)->item(1)->setCheckState(Qt::Unchecked);  // Which saves the list
		QVERIFY(rememberedTick(0));
	}

	// Such as on a removable drive that isn't there now
	void aMissingPluginStaysInTheList()
	{
		QTemporaryDir dir;
		const QString away = QDir::toNativeSeparators(dir.filePath("Away.dll"));
		seedPlugins(AppSettings::Wizard::Patch, {{away, true}, {besideTests("TestPlugin2.dll"), true}});

		Wizard w(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(w)->count(), 2);
		QVERIFY2(list(w)->item(0)->text().contains("Away.dll"), qPrintable(list(w)->item(0)->text()));
		QVERIFY(!(list(w)->item(0)->flags() & Qt::ItemIsUserCheckable));
		QCOMPARE((int)w.page->selection().tickedPaths().size(), 1);

		list(w)->item(1)->setCheckState(Qt::Unchecked);  // Which saves the list
		QCOMPARE(rememberedPluginPaths(), QStringList({away, besideTests("TestPlugin2.dll")}));
		QVERIFY(rememberedTick(0));
	}

	// It used to get a tick it couldn't lose when the page was shown again,
	// which counted as a plugin selected, though it wasn't used
	void aPluginThatFailsToLoadGetsNoTickWhenThePageIsShownAgain()
	{
		QTemporaryDir dir;
		const QString broken = QDir::toNativeSeparators(dir.filePath("Broken.dll"));
		QFile file(broken);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("not a DLL");
		file.close();
		seedPlugins(AppSettings::Wizard::Patch, {{broken, true}});

		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->initializePage();
		w.page->initializePage();
		QCOMPARE(list(w)->count(), 1);
		QVERIFY(!(list(w)->item(0)->flags() & Qt::ItemIsUserCheckable));
		QVERIFY(list(w)->item(0)->data(Qt::CheckStateRole).isNull());
		QVERIFY(w.page->selection().tickedPaths().empty());
		QVERIFY(!w.page->isComplete() || w.page->selection().tickedPaths().empty());
	}

	// It's loaded once it's there, the next time the page is shown, with its tick
	void aMissingPluginThatComesBackIsLoaded()
	{
		QTemporaryDir dir;
		const QString away = QDir::toNativeSeparators(dir.filePath("Away.dll"));
		seedPlugins(AppSettings::Wizard::Patch, {{away, true}});

		Wizard w(PluginPage::Mode::Patch, "Anything");
		QVERIFY(!(list(w)->item(0)->flags() & Qt::ItemIsUserCheckable));
		QVERIFY(QFile::copy(besideTests("TestPlugin2.dll"), away));
		w.page->initializePage();
		QCOMPARE(list(w)->count(), 1);
		QVERIFY(list(w)->item(0)->flags() & Qt::ItemIsUserCheckable);
		QCOMPARE(list(w)->item(0)->checkState(), Qt::Checked);
		QCOMPARE((int)w.page->selection().tickedPaths().size(), 1);
	}

	// Back and Next used to list it once more each time
	void aMissingPluginIsListedOnceHoweverOftenThePageIsShown()
	{
		QTemporaryDir dir;
		const QString away = QDir::toNativeSeparators(dir.filePath("Away.dll"));
		seedPlugins(AppSettings::Wizard::Patch, {{away, true}, {besideTests("TestPlugin2.dll"), true}});

		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->initializePage();
		w.page->initializePage();
		QCOMPARE(list(w)->count(), 2);

		list(w)->item(1)->setCheckState(Qt::Unchecked);  // Which saves the list
		QCOMPARE(rememberedPluginPaths(), QStringList({away, besideTests("TestPlugin2.dll")}));
	}

	// --- What runs as the page opens -------------------------------------------

	// A new-style plugin's description says all the page shows
	void aTickedNewStylePluginIsntRunUntilItsUsed()
	{
		QVERIFY(!isLoaded("TestPlugin2.dll"));
		rememberPlugins({"TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->setReadinessInput([]() { PluginManager::ReadinessInput input; input.targetPath = "C:\\Games\\StarCraft.exe"; return input; });
		w.page->initializePage();
		QCOMPARE(list(w)->item(0)->checkState(), Qt::Checked);
		QVERIFY(!isLoaded("TestPlugin2.dll"));

		list(w)->item(0)->setCheckState(Qt::Unchecked);
		list(w)->item(0)->setCheckState(Qt::Checked);
		QVERIFY(!isLoaded("TestPlugin2.dll"));
	}

	// An old-style plugin is run to learn its name. One that crashed MPQDraft
	// as it was, would crash it each time the page opened, and it could only
	// be taken off the list in the registry.
	void anOldStylePluginThatCrashedAsItWasLoadedIsntLoadedAgain()
	{
		QVERIFY(!isLoaded("TestPlugin.dll"));
		rememberPlugins({"TestPlugin.dll", "TestPlugin2.dll"});
		crashWhileLoading("TestPlugin.dll");
		for (int i = 0; i < 2; i++)
		{
			Wizard w(PluginPage::Mode::Patch, "Anything");
			QVERIFY(!isLoaded("TestPlugin.dll"));
			QCOMPARE(list(w)->count(), 2);
			QListWidgetItem* crashed = list(w)->item(0);
			QVERIFY2(crashed->text().contains("TestPlugin.dll") && crashed->text().contains("crashed"), qPrintable(crashed->text()));
			QVERIFY(!(crashed->flags() & Qt::ItemIsUserCheckable));
			QCOMPARE((int)w.page->selection().tickedPaths().size(), 1);

			// Its tick is kept, for when it's tried again
			list(w)->item(1)->setCheckState(Qt::Unchecked);
			list(w)->item(1)->setCheckState(Qt::Checked);
			QVERIFY(rememberedTick(0));
		}

		// Nor in the other wizard
		seedPlugins(AppSettings::Wizard::SEMPQ, {{besideTests("TestPlugin.dll"), true}});
		Wizard sempq(PluginPage::Mode::SEMPQ, "Anything");
		QVERIFY(!isLoaded("TestPlugin.dll"));
	}

	// The user adding it again is taken as wanting to try it again
	void aPluginThatCrashedIsLoadedWhenItsAddedAgain()
	{
		rememberPlugins({"TestPlugin.dll"});
		crashWhileLoading("TestPlugin.dll");
		{
			Wizard w(PluginPage::Mode::Patch, "Anything");
			w.page->addPlugins({besideTests("TestPlugin.dll")});
			QCOMPARE(list(w)->count(), 1);
			QCOMPARE(list(w)->item(0)->text(), QString("Test plugin (TestPlugin.dll)"));
			QCOMPARE(list(w)->item(0)->checkState(), Qt::Checked);
		}
		Wizard again(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(again)->item(0)->text(), QString("Test plugin (TestPlugin.dll)"));
		QCOMPARE(list(again)->item(0)->checkState(), Qt::Checked);
	}

	// Or removing it, after which it's like any other
	void aPluginThatCrashedIsForgottenWhenItsRemoved()
	{
		rememberPlugins({"TestPlugin.dll"});
		crashWhileLoading("TestPlugin.dll");
		{
			Wizard w(PluginPage::Mode::Patch, "Anything");
			list(w)->item(0)->setSelected(true);
			QMetaObject::invokeMethod(w.page, "onRemoveClicked");
			QCOMPARE(list(w)->count(), 0);
		}
		QVERIFY(AppSettings::crashedPlugins().isEmpty());
	}

	// A plugin that loads leaves no mark
	void aPluginThatLoadsIsntTakenForOneThatCrashed()
	{
		rememberPlugins({"TestPlugin.dll"});
		{
			Wizard w(PluginPage::Mode::Patch, "Anything");
			QCOMPARE(list(w)->item(0)->checkState(), Qt::Checked);
		}
		QVERIFY(AppSettings::loadingPlugin().isEmpty());
		QVERIFY(AppSettings::crashedPlugins().isEmpty());
	}

	// Removing the only plugin, when one is needed, used to leave Create SEMPQ enabled
	void removingAPluginUpdatesTheWizardsButtons()
	{
		seedPlugins(AppSettings::Wizard::SEMPQ, {{besideTests("TestPlugin2.dll"), true}});
		Wizard w(PluginPage::Mode::SEMPQ, "Anything");
		w.page->setPluginRequired([]() { return true; });
		w.page->initializePage();
		QVERIFY(w.page->isComplete());

		QSignalSpy completeChanged(w.page, &QWizardPage::completeChanged);
		list(w)->item(0)->setSelected(true);
		QMetaObject::invokeMethod(w.page, "onRemoveClicked");
		QVERIFY(!w.page->isComplete());
		QVERIFY(completeChanged.count() >= 1);
	}

	// Configure is enabled by the one selected plugin, and used to open the current one,
	// which needn't be the same: click one, and Ctrl+click another twice
	void configureOpensTheSelectedPlugin()
	{
		rememberPlugins({"TestPlugin2.dll", "TestPluginDiablo.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->initializePage();
		list(w)->setCurrentItem(list(w)->item(0));
		list(w)->setCurrentItem(list(w)->item(1), QItemSelectionModel::NoUpdate);
		QCOMPARE(list(w)->selectedItems(), QList<QListWidgetItem*>({list(w)->item(0)}));
		QVERIFY(w.page->findChild<QPushButton*>("configureButton")->isEnabled());

		// TestPlugin2 has settings, which open in a dialog; TestPluginDiablo has none
		QString shown;
		QTimer::singleShot(50, [&shown]() {
			if (QWidget* modal = QApplication::activeModalWidget()) {
				shown = modal->metaObject()->className();
				modal->close();
			}
		});
		QMetaObject::invokeMethod(w.page, "onConfigureClicked");
		QCOMPARE(shown, QString("PluginSettingsDialog"));
	}

	// The image comes from the plugin's DLL, and a greyed setting isn't listed, as it isn't used
	void aPluginsImageAndOnlyItsEnabledSettingsAreShown()
	{
		QTemporaryDir dir;
		const QString path = QDir::toNativeSeparators(dir.filePath("Banner.dll"));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(makeTestPE({{10, PLUGIN_DESCRIPTION_RESOURCE, "id=test.banner\nname=Banner\n"
			"[setting write_log]\ntype=bool\nlabel=Write a log\n"
			"[setting log_file]\ntype=output\nlabel=Log file\ndefault=a.log\nenabled_if=write_log:yes\n"},
			{10, PLUGIN_IMAGE_RESOURCE, "not a PNG, which is said in its place"}}));
		file.close();
		seedPlugins(AppSettings::Wizard::Patch, {{path, false}});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->initializePage();
		list(w)->setCurrentItem(list(w)->item(0));

		const auto isListed = [&w](const QString& text) {
			for (const QLabel* label : w.page->findChildren<QLabel*>()) {
				if (label->text().contains(text))
					return true;
			}
			return false;
		};
		QVERIFY(isListed("Write a log"));
		QVERIFY(!isListed("a.log"));

		bool hasImage = false;
		QTimer::singleShot(50, [&hasImage]() {
			if (QWidget* modal = QApplication::activeModalWidget()) {
				hasImage = modal->findChild<QLabel*>("pluginImage") != nullptr;
				modal->close();
			}
		});
		QMetaObject::invokeMethod(w.page, "onConfigureClicked");
		QVERIFY(hasImage);
	}

	// The SEMPQ wizard needs a plugin when it has no MPQ
	void aPluginCanBeRequired()
	{
		Wizard w(PluginPage::Mode::SEMPQ, "Anything");
		QVERIFY(w.page->isComplete());
		w.page->setPluginRequired([]() { return true; });
		QVERIFY(!w.page->isComplete());
	}
};

QTEST_MAIN(PluginPageTests)
#include "tst_pluginpage.moc"
