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
#include <QWizard>
#include <QListWidget>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include "app/gui/pluginpage.h"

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

	static QString besideTests(const QString& name)
	{
		return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/" + name);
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
		QCOMPARE(w.wizard.buttonText(QWizard::FinishButton), QString("&Launch"));
	}

	void theSEMPQWizardCreatesInEveryLanguage()
	{
		Wizard w(PluginPage::Mode::SEMPQ, QString::fromUtf8("MPQDraft \xE8\xA1\xA5\xE4\xB8\x81"));
		QCOMPARE(w.wizard.buttonText(QWizard::NextButton), QString("Create &SEMPQ"));
	}

	// Each wizard keeps its own list of plugins
	void eachModeKeepsItsOwnSettings()
	{
		QSettings settings;
		settings.setValue("SEMPQWizard/Plugin/plugins/0/path", besideTests("TestPlugin2.dll"));
		settings.setValue("SEMPQWizard/Plugin/plugins/0/checked", true);
		settings.sync();

		Wizard sempq(PluginPage::Mode::SEMPQ, "Anything");
		QCOMPARE(list(sempq)->count(), 1);
		Wizard patch(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(patch)->count(), 0);
	}

	// Seeds the patch wizard's list with these plugins, ticked
	static void rememberPlugins(const QStringList& names)
	{
		QSettings settings;
		for (int i = 0; i < names.size(); i++)
		{
			settings.setValue(QString("PatchWizard/Plugin/plugins/%1/path").arg(i), besideTests(names[i]));
			settings.setValue(QString("PatchWizard/Plugin/plugins/%1/checked").arg(i), true);
		}
		settings.sync();
	}

	// So that two versions of a plugin can be told apart
	void pluginsAreListedWithTheirVersionAndFileName()
	{
		rememberPlugins({"TestPlugin.dll", "TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(w)->count(), 2);
		QCOMPARE(list(w)->item(0)->text(), QString("Test plugin (TestPlugin.dll)"));
		QCOMPARE(list(w)->item(1)->text(), QString("Test plugin 2 2.0 (TestPlugin2.dll)"));
	}

	void aPluginsAuthorDescriptionAndPathAreInItsTooltip()
	{
		rememberPlugins({"TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		const QString tooltip = list(w)->item(0)->toolTip();
		QVERIFY2(tooltip.contains("MPQDraft"), qPrintable(tooltip));
		QVERIFY2(tooltip.contains("A plugin for the unit tests"), qPrintable(tooltip));
		QVERIFY2(tooltip.contains(besideTests("TestPlugin2.dll")), qPrintable(tooltip));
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
		QCOMPARE((int)w.page->getSelectedPluginPaths().size(), 1);

		// The tick comes back with the game
		game = "d2";
		w.page->initializePage();
		QCOMPARE(diablo->checkState(), Qt::Checked);
		QVERIFY(diablo->flags() & Qt::ItemIsUserCheckable);
		QCOMPARE(diablo->text(), QString("Test plugin for Diablo II (TestPluginDiablo.dll)"));
		QCOMPARE((int)w.page->getSelectedPluginPaths().size(), 2);
	}

	// TestPluginRelated needs TestPlugin2, so it's loaded after it, wherever it's listed
	void selectedPluginsAreGivenInTheOrderTheyAreLoadedIn()
	{
		rememberPlugins({"TestPluginRelated.dll", "TestPlugin.dll", "TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->initializePage();

		QStringList names;
		for (const std::string& path : w.page->getSelectedPluginPaths())
			names << QFileInfo(QString::fromStdString(path).replace('\\', '/')).fileName();
		QCOMPARE(names, QStringList({"TestPlugin.dll", "TestPlugin2.dll", "TestPluginRelated.dll"}));
		QVERIFY(w.page->isComplete());
		// The list itself stays as the user arranged it
		QVERIFY(list(w)->item(0)->text().contains("TestPluginRelated.dll"));
	}

	void aPluginWithoutTheOneItNeedsStopsTheWizard()
	{
		rememberPlugins({"TestPluginRelated.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->initializePage();
		QCOMPARE((int)w.page->getSelectedPluginPaths().size(), 1);
		QVERIFY(!w.page->isComplete());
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

	// New-style plugins are only asked once they're ticked, as that's when they're loaded
	void aNewStylePluginRefusingTheProgramIsUntickedWhenTicked()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		QSettings settings;
		settings.setValue("PatchWizard/Plugin/plugins/0/path", besideTests("TestPlugin2.dll"));
		settings.setValue("PatchWizard/Plugin/plugins/0/checked", false);
		settings.sync();
		Wizard w(PluginPage::Mode::Patch, "Anything");
		w.page->setReadinessInput([]() { PluginManager::ReadinessInput input; input.targetPath = "C:\\Games\\StarCraft.exe"; return input; });
		w.page->initializePage();
		QListWidgetItem* item = list(w)->item(0);
		QVERIFY(item->flags() & Qt::ItemIsUserCheckable);

		item->setCheckState(Qt::Checked);
		qunsetenv("MPQDRAFT_TEST_CANT_PATCH");
		QCOMPARE(item->checkState(), Qt::Unchecked);
		QVERIFY(!(item->flags() & Qt::ItemIsUserCheckable));
	}

	// Players may have another version of the game, which may not be installed here
	void theSEMPQWizardOnlyChecksTheGames()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		QSettings settings;
		settings.setValue("SEMPQWizard/Plugin/plugins/0/path", besideTests("TestPlugin.dll"));
		settings.setValue("SEMPQWizard/Plugin/plugins/0/checked", true);
		settings.sync();
		Wizard w(PluginPage::Mode::SEMPQ, "Anything");
		w.page->setReadinessInput([]() { PluginManager::ReadinessInput input; input.targetPath = "C:\\Games\\StarCraft.exe"; return input; });
		w.page->initializePage();
		qunsetenv("MPQDRAFT_TEST_CANT_PATCH");
		QCOMPARE(list(w)->item(0)->checkState(), Qt::Checked);
	}

	// --- Plugins that can't be loaded -----------------------------------------

	static QStringList rememberedPluginPaths()
	{
		QSettings settings;
		QStringList paths;
		for (int i = 0; settings.contains(QString("PatchWizard/Plugin/plugins/%1/path").arg(i)); i++)
			paths << settings.value(QString("PatchWizard/Plugin/plugins/%1/path").arg(i)).toString();
		return paths;
	}

	static bool rememberedTick(int i)
	{
		return QSettings().value(QString("PatchWizard/Plugin/plugins/%1/checked").arg(i)).toBool();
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

		QSettings settings;
		settings.setValue("PatchWizard/Plugin/plugins/0/path", broken);
		settings.setValue("PatchWizard/Plugin/plugins/0/checked", true);
		settings.setValue("PatchWizard/Plugin/plugins/1/path", besideTests("TestPlugin2.dll"));
		settings.setValue("PatchWizard/Plugin/plugins/1/checked", true);
		settings.sync();

		Wizard w(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(w)->count(), 2);
		QCOMPARE((int)w.page->getSelectedPluginPaths().size(), 1);
		list(w)->item(1)->setCheckState(Qt::Unchecked);  // Which saves the list
		QVERIFY(rememberedTick(0));
	}

	// Such as on a removable drive that isn't there now
	void aMissingPluginStaysInTheList()
	{
		QTemporaryDir dir;
		const QString away = QDir::toNativeSeparators(dir.filePath("Away.dll"));
		QSettings settings;
		settings.setValue("PatchWizard/Plugin/plugins/0/path", away);
		settings.setValue("PatchWizard/Plugin/plugins/0/checked", true);
		settings.setValue("PatchWizard/Plugin/plugins/1/path", besideTests("TestPlugin2.dll"));
		settings.setValue("PatchWizard/Plugin/plugins/1/checked", true);
		settings.sync();

		Wizard w(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(w)->count(), 2);
		QVERIFY2(list(w)->item(0)->text().contains("Away.dll"), qPrintable(list(w)->item(0)->text()));
		QVERIFY(!(list(w)->item(0)->flags() & Qt::ItemIsUserCheckable));
		QCOMPARE((int)w.page->getSelectedPluginPaths().size(), 1);

		list(w)->item(1)->setCheckState(Qt::Unchecked);  // Which saves the list
		QCOMPARE(rememberedPluginPaths(), QStringList({away, besideTests("TestPlugin2.dll")}));
		QVERIFY(rememberedTick(0));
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
