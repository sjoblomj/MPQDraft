/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Tests of what the GUI remembers between runs

#include <QtTest>
#include <QDir>
#include <QSettings>
#include "app/gui/helpers/appsettings.h"

class AppSettingsTests : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase()
	{
		// Not MPQDraft's own, so the tests don't change a user's
		QCoreApplication::setOrganizationName("MPQDraft Tests");
		QCoreApplication::setApplicationName("AppSettingsTests");
	}

	void init()
	{
		AppSettings::clear();
	}

	void cleanupTestCase()
	{
		AppSettings::clear();
	}

	// Settings saved by earlier versions are read, so the keys stay where they were
	void theKeysAreWhereEarlierVersionsKeptThem()
	{
		AppSettings::PatchTargetPage target;
		target.customTargetPath = "C:\\Game\\Game.exe";
		AppSettings::setPatchTargetPage(target);
		AppSettings::setLanguage("sv");
		// A full path on any system, such as C:/Mods/mod.mpq on Windows
		AppSettings::setLastFolderOf(AppSettings::Folder::SEMPQMPQ, QDir::rootPath() + "Mods/mod.mpq");
		AppSettings::setLoadingPlugin("C:\\plugin.qdp");

		QSettings settings;
		QCOMPARE(settings.value("PatchWizard/Target/customTargetPath").toString(), QString("C:\\Game\\Game.exe"));
		QCOMPARE(settings.value("language").toString(), QString("sv"));
		QCOMPARE(settings.value("SEMPQWizard/Directories/mpq").toString(), QDir::rootPath() + "Mods");
		QCOMPARE(settings.value("PluginCrashes/loading").toString(), QString("C:\\plugin.qdp"));

		settings.setValue("SEMPQWizard/Settings/sempqName", "Old mod");
		QCOMPARE(AppSettings::sempqSettingsPage().sempqName, QString("Old mod"));
	}

	// A name may have slashes, which QSettings would otherwise take for groups
	void rememberedApplicationsAreKeptByName()
	{
		AppSettings::RememberedApplication application;
		application.name = "StarCraft / 1.16\\Mine";
		application.executablePath = "C:\\Games\\StarCraft.exe";
		application.parameters = "-window";
		application.shuntCount = 1;
		application.extendedRedir = false;
		application.noSpawning = true;
		AppSettings::rememberApplication(application);

		QList<AppSettings::RememberedApplication> remembered = AppSettings::rememberedApplications();
		QCOMPARE(remembered.size(), 1);
		QCOMPARE(remembered[0].name, application.name);
		QCOMPARE(remembered[0].executablePath, application.executablePath);
		QCOMPARE(remembered[0].parameters, application.parameters);
		QCOMPARE(remembered[0].shuntCount, 1);
		QVERIFY(!remembered[0].extendedRedir);
		QVERIFY(remembered[0].noSpawning);
		QCOMPARE(remembered[0].iconPath, QString());

		// Saved again under the same name, it replaces the first
		application.iconPath = "C:\\icon.ico";
		AppSettings::rememberApplication(application);
		remembered = AppSettings::rememberedApplications();
		QCOMPARE(remembered.size(), 1);
		QCOMPARE(remembered[0].iconPath, QString("C:\\icon.ico"));

		AppSettings::forgetApplication(application.name);
		QVERIFY(AppSettings::rememberedApplications().isEmpty());
	}

	void quickLaunchesAreKeptInOrderWithAllTheyHave()
	{
		AppSettings::QuickLaunch first;
		first.name = "My mod / 1.0\\beta";
		first.iconPath = "C:\\icon.ico";
		first.program.name = "StarCraft";
		first.program.executablePath = "C:\\Games\\StarCraft.exe";
		first.program.iconPath = ":/icons/blizzard/Starcraft.ico";
		first.program.parameters = "-window";
		first.program.shuntCount = 1;
		first.program.extendedRedir = false;
		first.program.noSpawning = true;
		first.mpqs = QStringList({"C:\\b.mpq", "C:\\a.mpq"});
		AppSettings::PluginEntry plugin;
		plugin.path = "C:\\plugin.qdp";
		plugin.settings = {{"player", "Zeratul"}};
		first.plugins = {plugin};
		AppSettings::QuickLaunch second;
		second.name = "Another";
		QVERIFY(AppSettings::quickLaunches().isEmpty());
		AppSettings::saveQuickLaunch(first);
		AppSettings::saveQuickLaunch(second);

		QList<AppSettings::QuickLaunch> launches = AppSettings::quickLaunches();
		QCOMPARE(launches.size(), 2);
		QCOMPARE(launches[0].name, first.name);
		QCOMPARE(launches[0].iconPath, first.iconPath);
		QCOMPARE(launches[0].program.name, first.program.name);
		QCOMPARE(launches[0].program.executablePath, first.program.executablePath);
		QCOMPARE(launches[0].program.iconPath, first.program.iconPath);
		QCOMPARE(launches[0].program.parameters, first.program.parameters);
		QCOMPARE(launches[0].program.shuntCount, 1);
		QVERIFY(!launches[0].program.extendedRedir);
		QVERIFY(launches[0].program.noSpawning);
		QCOMPARE(launches[0].mpqs, first.mpqs);
		QCOMPARE(launches[0].plugins.size(), 1);
		QCOMPARE(launches[0].plugins[0].path, plugin.path);
		QVERIFY(launches[0].plugins[0].checked);
		QCOMPARE(launches[0].plugins[0].settings.at("player"), std::string("Zeratul"));
		QCOMPARE(launches[1].name, QString("Another"));

		// One saved under the same name, whatever its case, takes its place, and leaves nothing of it
		AppSettings::QuickLaunch replacement;
		replacement.name = first.name.toUpper();
		AppSettings::saveQuickLaunch(replacement);
		launches = AppSettings::quickLaunches();
		QCOMPARE(launches.size(), 2);
		QCOMPARE(launches[0].name, replacement.name);
		QVERIFY(launches[0].iconPath.isEmpty());
		QVERIFY(launches[0].mpqs.isEmpty());
		QVERIFY(launches[0].plugins.isEmpty());

		AppSettings::removeQuickLaunch(replacement.name);
		launches = AppSettings::quickLaunches();
		QCOMPARE(launches.size(), 1);
		QCOMPARE(launches[0].name, QString("Another"));
		AppSettings::removeQuickLaunch("Another");
		QVERIFY(AppSettings::quickLaunches().isEmpty());
	}

	void theMPQPageKeepsItsListInOrder()
	{
		AppSettings::MPQPage page;
		page.lastDirectory = "C:\\Mods";
		AppSettings::MPQEntry file;
		file.path = "C:\\Mods\\a.mpq";
		file.checked = false;
		AppSettings::MPQEntry folder;
		folder.path = "C:\\Mods\\Folder";
		folder.folder = true;
		folder.files = {qMakePair(QString("C:\\Mods\\Folder\\b.mpq"), true), qMakePair(QString("C:\\Mods\\Folder\\c.mpq"), false)};
		page.mpqs = {file, folder};
		AppSettings::setMPQPage(page);

		// A shorter list replaces it whole
		const AppSettings::MPQPage read = AppSettings::mpqPage();
		QCOMPARE(read.lastDirectory, QString("C:\\Mods"));
		QCOMPARE(read.mpqs.size(), 2);
		QCOMPARE(read.mpqs[0].path, file.path);
		QVERIFY(!read.mpqs[0].checked);
		QVERIFY(read.mpqs[1].folder);
		QCOMPARE(read.mpqs[1].files, folder.files);

		page.mpqs = {folder};
		AppSettings::setMPQPage(page);
		QCOMPARE(AppSettings::mpqPage().mpqs.size(), 1);
	}

	// Each wizard has its own plugins, with their settings
	void eachWizardHasItsOwnPlugins()
	{
		AppSettings::PluginPage patch;
		AppSettings::PluginEntry plugin;
		plugin.path = "C:\\plugin.qdp";
		plugin.settings = {{"player", "Zeratul"}};
		patch.plugins = {plugin};
		AppSettings::setPluginPage(AppSettings::Wizard::Patch, patch);

		QCOMPARE(AppSettings::pluginPage(AppSettings::Wizard::Patch).plugins.size(), 1);
		QCOMPARE(AppSettings::pluginPage(AppSettings::Wizard::Patch).plugins[0].settings.at("player"), std::string("Zeratul"));
		QVERIFY(AppSettings::pluginPage(AppSettings::Wizard::SEMPQ).plugins.isEmpty());
		QCOMPARE(QSettings().value("PatchWizard/Plugin/plugins/0/path").toString(), plugin.path);
	}

	// Without a game selected, the one selected before is kept
	void aTargetPageWithoutAGameKeepsTheOneBefore()
	{
		AppSettings::SEMPQTargetPage page;
		page.selectedGame = "StarCraft";
		page.customRegShuntCount = 2;
		AppSettings::setSEMPQTargetPage(page);
		page.selectedGame.clear();
		AppSettings::setSEMPQTargetPage(page);
		QCOMPARE(AppSettings::sempqTargetPage().selectedGame, QString("StarCraft"));
		QCOMPARE(AppSettings::sempqTargetPage().customRegShuntCount, 2);
	}

	void crashedPluginsAreForgottenWhenNoneAreLeft()
	{
		AppSettings::setCrashedPlugins({"C:\\a.qdp"});
		QCOMPARE(AppSettings::crashedPlugins(), QStringList({"C:\\a.qdp"}));
		AppSettings::setCrashedPlugins({});
		QVERIFY(!QSettings().contains("PluginCrashes/crashed"));
		AppSettings::setLoadingPlugin("");
		QVERIFY(!QSettings().contains("PluginCrashes/loading"));
	}
};

QTEST_GUILESS_MAIN(AppSettingsTests)
#include "tst_appsettings.moc"
