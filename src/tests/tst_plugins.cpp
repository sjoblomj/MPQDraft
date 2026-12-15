/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_plugins.cpp : Tests loading plugins in MPQDraft itself, for the wizards.
// Covers both old-style plugins (GetMPQDraftPlugin) and new-style ones
// (GetMPQDraftPlugin2), and that a plugin giving unexpected module counts can't
// overflow MPQDraft's buffers. The plugin interface has no capacity parameter,
// so MPQDraft has to be careful about what it believes.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <QDir>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>
#include "core/PluginManager.h"
#include "core/PluginLoader.h"
#include "core/PluginDescription.h"
#include "core/PluginSettings.h"
#include "core/PatcherLimits.h"
#include "version_rc.h"
#include <QFile>
#include <QTemporaryDir>
#include "common/FunctionCast.h"


// The Windows display language, as plugins are told it when MPQDraft's own isn't
// known, such as "en-US"
static QString windowsLanguage()
{
	char szLanguage[16] = "", szCountry[16] = "";
	const LCID lcid = MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT);
	if (!GetLocaleInfoA(lcid, LOCALE_SISO639LANGNAME, szLanguage, sizeof(szLanguage)))
		return "en";
	if (!GetLocaleInfoA(lcid, LOCALE_SISO3166CTRYNAME, szCountry, sizeof(szCountry)))
		return szLanguage;
	return QString("%1-%2").arg(szLanguage, szCountry);
}

class PluginTests : public QObject
{
	Q_OBJECT

private:
	static std::string pluginPath(const QString& name = "TestPlugin.dll")
	{
		return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/" + name).toStdString();
	}

	static std::string newStylePluginPath()
	{
		return pluginPath("TestPlugin2.dll");
	}

	// Whether the plugin can be added and used. New-style plugins are only
	// loaded once they're used, such as when they're selected.
	static bool loads(const std::string& path)
	{
		PluginManager manager;
		CoreMessage errorMessage;
		return manager.addPlugin(path, errorMessage) && manager.validateSelection({path}).valid;
	}

	// Collects the plugins' reports, as TestPlugin2's DllMain does when it runs
	struct Report
	{
		QTemporaryDir dir;
		Report() { qputenv("MPQDRAFT_TEST_REPORT", QDir::toNativeSeparators(dir.filePath("report.txt")).toLocal8Bit()); }
		bool pluginRan() const { return QFile::exists(dir.filePath("report.txt")); }

		// The last value reported for a key
		QString value(const QString& key) const
		{
			QString value = "(not reported)";
			QFile file(dir.filePath("report.txt"));
			if (file.open(QIODevice::ReadOnly | QIODevice::Text))
			{
				while (!file.atEnd())
				{
					const QString line = QString::fromUtf8(file.readLine()).trimmed();
					if (line.startsWith(key + "="))
						value = line.mid(key.length() + 1);
				}
			}
			return value;
		}
	};

	static PluginManager::ReadinessInput readinessFor(const std::vector<std::string>& plugins)
	{
		PluginManager::ReadinessInput input;
		input.plugins = plugins;
		return input;
	}

	static void setModuleCounts(int count, int returned)
	{
		qputenv("MPQDRAFT_TEST_MODULES", QString("%1,%2").arg(count).arg(returned).toLatin1());
	}

	// A plugin's modules, or none if they're refused
	static std::vector<MPQDRAFTPLUGINMODULE> modulesOf(PluginManager& manager, const std::string& path)
	{
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		manager.getPluginModules(path, modules, error);
		return modules;
	}

	// Modules are fetched once per call, so each test gets its own manager
	static std::vector<MPQDRAFTPLUGINMODULE> modulesWithCounts(int count, int returned, const std::string& path = pluginPath())
	{
		setModuleCounts(count, returned);

		PluginManager manager;
		CoreMessage errorMessage;
		if (!manager.addPlugin(path, errorMessage))
			qFatal("Could not load the test plugin: %s", errorMessage.text().c_str());

		return modulesOf(manager, path);
	}

private slots:
	void cleanup()
	{
		qunsetenv("MPQDRAFT_TEST_MODULES");
		qunsetenv("MPQDRAFT_TEST_UNTERMINATED");
		qunsetenv("MPQDRAFT_TEST_COUNT_FAILS");
		qunsetenv("MPQDRAFT_TEST_EXECUTE_MODULES");
		qunsetenv("MPQDRAFT_TEST_STRUCT_SIZE");
		qunsetenv("MPQDRAFT_TEST_NO_INIT");
		qunsetenv("MPQDRAFT_TEST_REPORT");
		qunsetenv("MPQDRAFT_TEST_MODULE_ID_ZERO");
		qunsetenv("MPQDRAFT_TEST_MESSAGE_NOT_UTF8");
		qunsetenv("MPQDRAFT_TEST_SAME_MODULE_IDS");
		qunsetenv("MPQDRAFT_TEST_SAME_MODULE_FILES");
		qunsetenv("MPQDRAFT_TEST_FIRST_MODULE_ID");
		qunsetenv("MPQDRAFT_TEST_CANT_PATCH");
		qunsetenv("MPQDRAFT_TEST_NO_MESSAGE");
		qunsetenv("MPQDRAFT_TEST_TEXT");
		qunsetenv("MPQDRAFT_TEST_NOT_READY");
		qunsetenv("MPQDRAFT_TEST_WARN");
		qunsetenv("MPQDRAFT_TEST_LONG_WARNING");
		qunsetenv("MPQDRAFT_TEST_NO_CHECK");
		qunsetenv("MPQDRAFT_TEST_LATE_REPORT");
		qunsetenv("MPQDRAFT_TEST_GUARDED");
		qunsetenv("MPQDRAFT_TEST_FAIL_ATTACH");
		SetPluginLanguage("");
	}

	// --- New-style plugins --------------------------------------------------

	void newStylePluginsAreLoaded()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));

		const PluginInfo* info = manager.getPluginInfo(newStylePluginPath());
		QVERIFY(info);
		QCOMPARE(QString::fromStdString(info->strPluginName), QString("Test plugin 2"));
	}

	// MPQDraft gives each new-style plugin its own component number, which all
	// its modules share, rather than the plugin choosing one
	void newStylePluginsGetComponentNumbersFromMPQDraft()
	{
		QTemporaryDir dir;
		const std::string first = QDir::toNativeSeparators(dir.filePath("First.dll")).toStdString();
		const std::string second = QDir::toNativeSeparators(dir.filePath("Second.dll")).toStdString();
		QVERIFY(QFile::copy(QString::fromStdString(newStylePluginPath()), QString::fromStdString(first)));
		QVERIFY(QFile::copy(QString::fromStdString(newStylePluginPath()), QString::fromStdString(second)));

		setModuleCounts(2, 2);
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(first, errorMessage));
		QVERIFY(manager.addPlugin(second, errorMessage));

		const std::vector<MPQDRAFTPLUGINMODULE> firstModules = modulesOf(manager, first);
		const std::vector<MPQDRAFTPLUGINMODULE> secondModules = modulesOf(manager, second);
		QCOMPARE((int)firstModules.size(), 3);
		QCOMPARE((int)secondModules.size(), 3);
		for (const MPQDRAFTPLUGINMODULE& module : firstModules)
			QCOMPARE(module.dwComponentID, firstModules[0].dwComponentID);
		for (const MPQDRAFTPLUGINMODULE& module : secondModules)
			QCOMPARE(module.dwComponentID, secondModules[0].dwComponentID);
		QVERIFY(firstModules[0].dwComponentID != secondModules[0].dwComponentID);
		QVERIFY(firstModules[0].dwComponentID != MPQDRAFT_COMPONENT);
	}

	// Old-style plugins choose their own IDs. Two with the same one would get
	// each other's files in the game.
	void pluginsSharingAComponentNumberCantBeSelectedTogether()
	{
		QTemporaryDir dir;
		const std::string copy = QDir::toNativeSeparators(dir.filePath("Copy.dll")).toStdString();
		QVERIFY(QFile::copy(QString::fromStdString(pluginPath()), QString::fromStdString(copy)));

		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(copy, errorMessage));
		const PluginManager::ValidationResult result = manager.validateSelection({pluginPath(), copy});
		QVERIFY(!result.valid);
		QVERIFY(!result.errorMessage.empty());
	}

	// A plugin written in C, which exports GetMPQDraftPlugin2 with
	// __declspec(dllexport) and no .def file. MinGW then names it
	// "GetMPQDraftPlugin2@8". Its name, from its description, is in UTF-8.
	void newStylePluginsInCWithoutADefFileAreLoaded()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath("TestPluginC.dll"), errorMessage));
		QCOMPARE(QString::fromStdString(manager.getPluginInfo(pluginPath("TestPluginC.dll"))->strPluginName), QString::fromUtf8("C test plugin \xC3\xA9"));
	}

	// A plugin in C++ with both interfaces, exported as the SDK's guide says.
	// Old versions of MPQDraft only look for GetMPQDraftPlugin under its plain
	// name. The header used to declare it as C++, so its definition had a C++
	// name, which the .def file couldn't export.
	void aPluginWithBothInterfacesExportsTheOldOneUnderItsPlainName()
	{
		HMODULE hPlugin = LoadLibraryA(pluginPath("TestPluginBoth.dll").c_str());
		QVERIFY(hPlugin);
		QVERIFY(GetProcAddress(hPlugin, "GetMPQDraftPlugin"));
		QVERIFY(HasNewStyleEntryPoint(hPlugin));
		FreeLibrary(hPlugin);

		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY2(manager.addPlugin(pluginPath("TestPluginBoth.dll"), errorMessage), errorMessage.text().c_str());
		QCOMPARE(QString::fromStdString(manager.getPluginInfo(pluginPath("TestPluginBoth.dll"))->idText()), QString("org.mpqdraft.both"));
	}

	// --- Descriptions -------------------------------------------------------

	void newStylePluginsTakeTheirNameAndIDFromTheirDescription()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		const PluginInfo* info = manager.getPluginInfo(newStylePluginPath());
		QCOMPARE(QString::fromStdString(info->strPluginName), QString("Test plugin 2"));
		QCOMPARE(QString::fromStdString(info->description.id), QString("org.mpqdraft.test2"));
		QCOMPARE(QString::fromStdString(info->description.version), QString("2.0"));
	}

	// TestPlugin2's DllMain reports "plugin.loaded=1" when it runs
	void readingADescriptionRunsNoPluginCode()
	{
		QTemporaryDir dir;
		qputenv("MPQDRAFT_TEST_REPORT", QDir::toNativeSeparators(dir.filePath("report.txt")).toLocal8Bit());

		bool found = false;
		std::string text;
		std::string error;
		QVERIFY(ReadPluginDescriptionText(newStylePluginPath(), found, text, error));
		QVERIFY(found);
		QVERIFY(QString::fromStdString(text).contains("org.mpqdraft.test2"));
		QVERIFY(!QFile::exists(dir.filePath("report.txt")));

		// Checks that the report would have shown it
		HMODULE hPlugin = LoadLibraryA(newStylePluginPath().c_str());
		QVERIFY(hPlugin);
		FreeLibrary(hPlugin);
		QVERIFY(QFile::exists(dir.filePath("report.txt")));
	}

	// The test plugins that only these tests use are built without the
	// plugin's game side, so they have no game callbacks even when asked for
	// them; TestPlugin2 has them
	void onlyTheTestPluginsForGamesHaveGameCallbacks_data()
	{
		QTest::addColumn<QString>("plugin");
		QTest::addColumn<bool>("inGames");
		QTest::newRow("TestPlugin2") << "TestPlugin2.dll" << true;
		QTest::newRow("TestPluginRelated") << "TestPluginRelated.dll" << true;
		QTest::newRow("TestPluginRequired") << "TestPluginRequired.dll" << false;
		QTest::newRow("TestPlugin2MSVC") << "TestPlugin2MSVC.dll" << false;
	}

	void onlyTheTestPluginsForGamesHaveGameCallbacks()
	{
		QFETCH(QString, plugin);
		QFETCH(bool, inGames);

		qputenv("MPQDRAFT_TEST_ON_EXIT", "1");
		qputenv("MPQDRAFT_TEST_MPQ_CHANGES", "patch.txt");
		qputenv("MPQDRAFT_TEST_WINDOW", "1");
		HMODULE hPlugin = LoadLibraryA(pluginPath(plugin).c_str());
		QVERIFY(hPlugin);
		typedef BOOL (WINAPI *EntryPtr)(const MPQDRAFTHOST2*, const MPQDRAFTPLUGIN2**);
		EntryPtr pfnEntry = FunctionCast<EntryPtr>(GetProcAddress(hPlugin, "GetMPQDraftPlugin2"));
		if (!pfnEntry)
			pfnEntry = FunctionCast<EntryPtr>(GetProcAddress(hPlugin, "_GetMPQDraftPlugin2@8"));
		const MPQDRAFTPLUGIN2* lpPlugin = NULL;
		const bool bEntered = pfnEntry && pfnEntry(NULL, &lpPlugin) && lpPlugin;
		const bool bHasExit = bEntered && lpPlugin->OnGameExit;
		const bool bHasMPQChange = bEntered && lpPlugin->OnMPQChange;
		const bool bHasWindow = bEntered && lpPlugin->OnGameWindow;
		const bool bHasInit = bEntered && lpPlugin->InitializePlugin;
		FreeLibrary(hPlugin);
		qunsetenv("MPQDRAFT_TEST_ON_EXIT");
		qunsetenv("MPQDRAFT_TEST_MPQ_CHANGES");
		qunsetenv("MPQDRAFT_TEST_WINDOW");

		QVERIFY(bEntered);
		QVERIFY(bHasInit);
		QCOMPARE(bHasExit, inGames);
		QCOMPARE(bHasMPQChange, inGames);
		QCOMPARE(bHasWindow, inGames);
	}

	// --- Loading only when needed --------------------------------------------

	void addingANewStylePluginRunsNone()
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QCOMPARE(QString::fromStdString(manager.getPluginInfo(newStylePluginPath())->strPluginName), QString("Test plugin 2"));
		QVERIFY(!report.pluginRan());
	}

	void newStylePluginsRunOnceSelected()
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.validateSelection({newStylePluginPath()}).valid);
		QVERIFY(report.pluginRan());
	}

	void newStylePluginsRunWhenTheirModulesAreNeeded()
	{
		Report report;
		setModuleCounts(2, 2);
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QCOMPARE((int)modulesOf(manager, newStylePluginPath()).size(), 3);
		QVERIFY(report.pluginRan());
	}

	void newStylePluginsRunWhenAskedIfReady()
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(manager.checkReadiness(readinessFor({newStylePluginPath()}), messages));
		QVERIFY(report.pluginRan());
	}

	// TestPluginC has no DllMain report, so only TestPlugin2 can be the one that ran
	void pluginsThatArentSelectedDontRun()
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(pluginPath("TestPluginC.dll"), errorMessage));
		QVERIFY(manager.validateSelection({pluginPath("TestPluginC.dll")}).valid);
		QVERIFY(!report.pluginRan());
	}

	// A plugin that turns out to be broken when it's loaded is reported then
	void aNewStylePluginThatFailsToLoadSaysSoWhenUsed()
	{
		qputenv("MPQDRAFT_TEST_STRUCT_SIZE", "8");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));

		const PluginManager::ValidationResult result = manager.validateSelection({newStylePluginPath()});
		QVERIFY(!result.valid);
		QVERIFY(QString::fromStdString(result.errorMessage.text()).contains("Test plugin 2"));

		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(!manager.checkReadiness(readinessFor({newStylePluginPath()}), messages));
		QCOMPARE((int)messages.size(), 1);
		QVERIFY(messages[0].error);
		QVERIFY(QString::fromStdString(messages[0].text.text()).contains("Test plugin 2"));
		QVERIFY(modulesOf(manager, newStylePluginPath()).empty());
	}

	// --- Language -----------------------------------------------------------

	void pluginsAreToldTheWindowsLanguageUntilMPQDraftsIsKnown()
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.validateSelection({newStylePluginPath()}).valid);
		QCOMPARE(report.value("host.language"), windowsLanguage());
	}

	void pluginsAreToldTheLanguageMPQDraftIsShownIn()
	{
		Report report;
		QVERIFY(SetPluginLanguage("sv"));
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.validateSelection({newStylePluginPath()}).valid);
		QCOMPARE(report.value("host.language"), QString("sv"));
	}

	// The plugin keeps the host it was given, and reads the language from it in GetModules
	void pluginsSeeTheLanguageChange()
	{
		Report report;
		QVERIFY(SetPluginLanguage("sv"));
		setModuleCounts(1, 1);
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.validateSelection({newStylePluginPath()}).valid);
		QCOMPARE(report.value("host.language.now"), QString("sv"));

		QVERIFY(SetPluginLanguage("zh-CN"));
		modulesOf(manager, newStylePluginPath());
		QCOMPARE(report.value("host.language.now"), QString("zh-CN"));
	}

	// The wizards show what the plugin manager has, so that's where the language is chosen
	void aPluginsDescriptionIsInTheLanguageMPQDraftIsShownIn()
	{
		QVERIFY(SetPluginLanguage("sv"));
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		const PluginInfo* info = manager.getPluginInfo(newStylePluginPath());
		QVERIFY(info);
		QCOMPARE(QString::fromStdString(info->strPluginName), QString("Testinsticksprogram 2"));
		QCOMPARE(QString::fromUtf8(info->description.description.c_str()), QString::fromUtf8("Ett insticksprogram f\xC3\xB6r enhetstesterna"));
		const PluginSetting& quality = info->description.settings.back();
		QCOMPARE(QString::fromStdString(quality.label), QString("Kvalitet"));
		QCOMPARE(QString::fromUtf8(quality.choices[0].label.c_str()), QString::fromUtf8("L\xC3\xA5g"));
		QCOMPARE(QString::fromStdString(quality.choices[1].label), QString("High"));
	}

	void aPluginsDescriptionIsAsWrittenInALanguageItHasNotGot()
	{
		QVERIFY(SetPluginLanguage("ko"));
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QCOMPARE(QString::fromStdString(manager.getPluginInfo(newStylePluginPath())->strPluginName), QString("Test plugin 2"));
	}

	// The plugin is loaded once it's used, and keeps the name it's shown by
	void aTranslatedPluginKeepsItsNameWhenItIsLoaded()
	{
		QVERIFY(SetPluginLanguage("sv"));
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.validateSelection({newStylePluginPath()}).valid);
		QCOMPARE(QString::fromStdString(manager.getPluginInfo(newStylePluginPath())->strPluginName), QString("Testinsticksprogram 2"));
	}

	// --- The plugin SDK's sample plugin -------------------------------------

	void theSamplePluginIsListedWithItsSettings()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY2(manager.addPlugin(pluginPath("SamplePlugin.dll"), errorMessage), errorMessage.text().c_str());
		const PluginInfo* info = manager.getPluginInfo(pluginPath("SamplePlugin.dll"));
		QVERIFY(info);
		QCOMPARE(QString::fromStdString(info->strPluginName), QString("File log (sample plugin)"));
		QCOMPARE(QString::fromStdString(info->description.id), QString("org.mpqdraft.sample.filelog"));
		QCOMPARE((int)info->description.settings.size(), 3);
		QCOMPARE(QString::fromStdString(info->description.settings[2].defaultValue), QString("hundred"));
		QVERIFY2(manager.validateSelection({pluginPath("SamplePlugin.dll")}).valid, "The sample plugin could not be loaded");
	}

	void theSamplePluginIsTranslated()
	{
		QVERIFY(SetPluginLanguage("sv"));
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath("SamplePlugin.dll"), errorMessage));
		const PluginInfo* info = manager.getPluginInfo(pluginPath("SamplePlugin.dll"));
		QCOMPARE(QString::fromStdString(info->strPluginName), QString("Fillogg (exempelinsticksprogram)"));
		QCOMPARE(QString::fromStdString(info->description.settings[2].choices[2].label), QString("Aldrig"));
	}

	void onlyLanguageTagsAreAccepted()
	{
		QVERIFY(SetPluginLanguage("ko"));
		QVERIFY(!SetPluginLanguage("not a language"));
		QVERIFY(!SetPluginLanguage("sv;rm -rf"));
		QVERIFY(!SetPluginLanguage("abcdefghijklmnop"));  // 16 characters, with no room for the final NULL

		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.validateSelection({newStylePluginPath()}).valid);
		QCOMPARE(report.value("host.language"), QString("ko"));
	}

	void oldStylePluginsHaveNoDescription()
	{
		bool found = true;
		std::string text;
		std::string error;
		QVERIFY(ReadPluginDescriptionText(pluginPath(), found, text, error));
		QVERIFY(!found);
	}

	// Windows says why it couldn't load the file, rather than MPQDraft guessing
	void aPluginThatIsNotADllIsRefusedWithWindowsReason()
	{
		QTemporaryDir dir;
		const QString path = dir.filePath("Broken.qdp");
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("MZ, but not a DLL");
		file.close();

		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(!manager.addPlugin(QDir::toNativeSeparators(path).toStdString(), errorMessage));
		const QString text = QString::fromStdString(errorMessage.text());
		QVERIFY2(text.contains("(error "), qPrintable(text));
		QVERIFY2(!text.contains("missing required dependencies"), qPrintable(text));
		QVERIFY2(!text.contains("%1"), qPrintable(text));
	}

	// Added again, a plugin that was refused is refused again, for the same
	// reason, rather than taken as added
	void aPluginRefusedBeforeIsRefusedAgain()
	{
		QTemporaryDir dir;
		const QString path = dir.filePath("Broken.qdp");
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("MZ, but not a DLL");
		file.close();

		PluginManager manager;
		CoreMessage first, second;
		QVERIFY(!manager.addPlugin(QDir::toNativeSeparators(path).toStdString(), first));
		QVERIFY(!manager.addPlugin(QDir::toNativeSeparators(path).toStdString(), second));
		QCOMPARE(QString::fromStdString(second.text()), QString::fromStdString(first.text()));
		QVERIFY(!manager.getPluginInfo(QDir::toNativeSeparators(path).toStdString()));
	}

	// ERROR_DLL_INIT_FAILED, rather than a guess at a missing DLL
	void aPluginWindowsWontLoadIsRefusedWithWindowsReason()
	{
		qputenv("MPQDRAFT_TEST_FAIL_ATTACH", "1");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(!manager.addPlugin(pluginPath(), errorMessage));
		const QString text = QString::fromStdString(errorMessage.text());
		QVERIFY2(text.contains("(error 1114)"), qPrintable(text));
		QVERIFY2(!text.contains("missing required dependencies"), qPrintable(text));
	}

	// A new-style plugin is only loaded once it's used, and says why then
	void aNewStylePluginWindowsWontLoadSaysWhyWhenUsed()
	{
		qputenv("MPQDRAFT_TEST_FAIL_ATTACH", "1");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		const PluginManager::ValidationResult result = manager.validateSelection({newStylePluginPath()});
		QVERIFY(!result.valid);
		const QString text = QString::fromStdString(result.errorMessage.text());
		QVERIFY2(text.contains("(error 1114)"), qPrintable(text));
		QVERIFY2(!text.contains("missing required dependencies"), qPrintable(text));
	}

	void newStylePluginsWithoutADescriptionAreRefused()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(!manager.addPlugin(pluginPath("TestPlugin2NoDescription.dll"), errorMessage));
		QVERIFY(QString::fromStdString(errorMessage.text()).contains("description"));
	}

	// TestPluginFuture says it needs MPQDraft from 9999-12-31
	void pluginsNeedingANewerMPQDraftAreRefusedWithoutRunningThem()
	{
		QTemporaryDir dir;
		qputenv("MPQDRAFT_TEST_REPORT", QDir::toNativeSeparators(dir.filePath("report.txt")).toLocal8Bit());

		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(!manager.addPlugin(pluginPath("TestPluginFuture.dll"), errorMessage));
		QVERIFY(QString::fromStdString(errorMessage.text()).contains("9999-12-31"));
		QVERIFY(!QFile::exists(dir.filePath("report.txt")));
	}

	void twoCopiesOfTheSamePluginCantBeSelectedTogether()
	{
		QTemporaryDir dir;
		const std::string copy = QDir::toNativeSeparators(dir.filePath("Copy.dll")).toStdString();
		QVERIFY(QFile::copy(QString::fromStdString(newStylePluginPath()), QString::fromStdString(copy)));

		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(copy, errorMessage));
		const PluginManager::ValidationResult result = manager.validateSelection({newStylePluginPath(), copy});
		QVERIFY(!result.valid);
		QVERIFY(QString::fromStdString(result.errorMessage.text()).contains("Test plugin 2"));
	}

	// TestPluginRelated needs TestPlugin2, and conflicts with TestPluginDiablo
	void selectedPluginsAreOrderedByWhatTheyNeed()
	{
		PluginManager manager;
		CoreMessage errorMessage, error;
		const std::string related = pluginPath("TestPluginRelated.dll");
		QVERIFY(manager.addPlugin(related, errorMessage));
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));

		std::vector<std::string> ordered;
		QVERIFY2(manager.orderSelection({related, pluginPath(), newStylePluginPath()}, ordered, error), error.text().c_str());
		QCOMPARE(ordered, std::vector<std::string>({pluginPath(), newStylePluginPath(), related}));
		// Without running any of them
		QVERIFY(!manager.getPluginInfo(related)->hDLLModule);

		QVERIFY(manager.validateSelection({related, pluginPath(), newStylePluginPath()}).valid);
	}

	// An old-style plugin's ID is the number it gives in Identify, written as "0x54455354"
	void oldStylePluginsAreNamedByTheirNumbers()
	{
		PluginManager manager;
		CoreMessage errorMessage, error;
		const std::string related = pluginPath("TestPluginRelated.dll");
		QVERIFY(manager.addPlugin(related, errorMessage));
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));

		std::vector<std::string> ordered;
		QVERIFY2(manager.orderSelection({newStylePluginPath(), related, pluginPath()}, ordered, error), error.text().c_str());
		QCOMPARE(ordered, std::vector<std::string>({newStylePluginPath(), pluginPath(), related}));
	}

	void aPluginWithoutTheOneItNeedsCantBeSelected()
	{
		PluginManager manager;
		CoreMessage errorMessage, error;
		const std::string related = pluginPath("TestPluginRelated.dll");
		QVERIFY(manager.addPlugin(related, errorMessage));

		std::vector<std::string> ordered;
		QVERIFY(!manager.orderSelection({related}, ordered, error));
		QVERIFY2(QString::fromStdString(error.text()).contains("org.mpqdraft.test2"), error.text().c_str());
		QCOMPARE(ordered, std::vector<std::string>({related}));

		// Named, once it's in the list
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		const PluginManager::ValidationResult result = manager.validateSelection({related});
		QVERIFY(!result.valid);
		QVERIFY2(QString::fromStdString(result.errorMessage.text()).contains("Test plugin 2"), result.errorMessage.text().c_str());
		QVERIFY2(QString::fromStdString(result.errorMessage.text()).contains("Related test plugin"), result.errorMessage.text().c_str());
	}

	void pluginsThatConflictCantBeSelectedTogether()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		const std::string related = pluginPath("TestPluginRelated.dll"), diablo = pluginPath("TestPluginDiablo.dll");
		QVERIFY(manager.addPlugin(related, errorMessage));
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(diablo, errorMessage));

		const PluginManager::ValidationResult result = manager.validateSelection({newStylePluginPath(), diablo, related});
		QVERIFY(!result.valid);
		QVERIFY2(QString::fromStdString(result.errorMessage.text()).contains("Test plugin for Diablo II"), result.errorMessage.text().c_str());
		QVERIFY2(QString::fromStdString(result.errorMessage.text()).contains("Related test plugin"), result.errorMessage.text().c_str());
	}

	// The same, as Visual C++ names it: "_GetMPQDraftPlugin2@8"
	void newStylePluginsWithVisualCDecorationAreLoaded()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath("TestPlugin2MSVC.dll"), errorMessage));
		QCOMPARE(QString::fromStdString(manager.getPluginInfo(pluginPath("TestPlugin2MSVC.dll"))->strPluginName), QString("Test plugin 2"));
	}

	void newStylePluginModulesAreReturned()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(3, 3, newStylePluginPath());
		QCOMPARE((int)modules.size(), 4);
		QVERIFY(modules[0].bExecute);
		QCOMPARE(QByteArray(modules[3].szModuleFileName), QByteArray("module3.dat"));
	}

	// The test plugin leaves out all the optional functions
	void newStylePluginsWithoutOptionalFunctionsWork()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(manager.configurePlugin(newStylePluginPath(), nullptr));
		QVERIFY(manager.validateSelection({newStylePluginPath()}).valid);
	}

	// Plugins built for this version must keep working in later ones, so these
	// can never change once released. Later versions only add to the end.
	void theFirstVersionsLayoutIsFixed()
	{
		QCOMPARE((int)MPQDRAFTHOST2_SIZE_V1, 28);
		QCOMPARE((int)offsetof(MPQDRAFTHOST2, szLanguage), 12);
		QCOMPARE((int)sizeof(((MPQDRAFTHOST2*)0)->szLanguage), 16);
		QCOMPARE((int)MPQDRAFTSERVER2_SIZE_V1, 84);
		QCOMPARE((int)offsetof(MPQDRAFTSERVER2, Report), 52);
		QCOMPARE((int)offsetof(MPQDRAFTSERVER2, HookFunction), 56);
		QCOMPARE((int)offsetof(MPQDRAFTSERVER2, FindModule), 60);
		QCOMPARE((int)offsetof(MPQDRAFTSERVER2, ProvideInterface), 64);
		QCOMPARE((int)offsetof(MPQDRAFTSERVER2, GetPluginInterface), 68);
		QCOMPARE((int)offsetof(MPQDRAFTSERVER2, lpszGame), 8);
		QCOMPARE((int)offsetof(MPQDRAFTSERVER2, GetOpenMPQs), 44);
		QCOMPARE((int)offsetof(MPQDRAFTSERVER2, ReadMPQFile), 48);
		QCOMPARE((int)MPQDRAFTMPQINFO2_SIZE_V1, 20 + MPQDRAFT_MAX_PATH_UTF8);
		QCOMPARE((int)offsetof(MPQDRAFTMPQINFO2, dwPatchIndex), 12);
		QCOMPARE((int)offsetof(MPQDRAFTMPQINFO2, hMPQ), 16);
		QCOMPARE((int)offsetof(MPQDRAFTMPQINFO2, szFileName), 20);
		QCOMPARE((int)MPQDRAFTPLUGIN2_SIZE_V1, 36);
		QCOMPARE((int)MPQDRAFTCALL2_SIZE_V1, 8);
		QCOMPARE((int)MPQDRAFTLAUNCH2_SIZE_V1, 56);
		QCOMPARE((int)offsetof(MPQDRAFTPLUGIN2, OnMPQChange), 24);
		QCOMPARE((int)offsetof(MPQDRAFTPLUGIN2, OnGameWindow), 28);
		QCOMPARE((int)sizeof(MPQDRAFTMODULE2), 4 + MPQDRAFT_MAX_PATH_UTF8);
		QCOMPARE((int)MPQDRAFT_MAX_PATH_UTF8, 1024);
		QCOMPARE((int)offsetof(MPQDRAFTPLUGIN2, InitializePlugin), 16);
		QCOMPARE((int)offsetof(MPQDRAFTPLUGIN2, OnGameExit), 20);
		QCOMPARE((int)offsetof(MPQDRAFTPLUGIN2, CheckReady), 8);
		QCOMPARE((int)sizeof(MPQDRAFTPLUGININFO2), 12);
		QCOMPARE((int)MPQDRAFTREADINESS2_SIZE_V1, 56);
	}

	void newStylePluginsAreOnlyReadUpToTheirSize()
	{
		qputenv("MPQDRAFT_TEST_GUARDED", "1");
		QVERIFY(loads(newStylePluginPath()));
	}

	void newStylePluginsOfTheFirstVersionAreAccepted()
	{
		qputenv("MPQDRAFT_TEST_STRUCT_SIZE", QByteArray::number((int)MPQDRAFTPLUGIN2_SIZE_V1));
		QVERIFY(loads(newStylePluginPath()));
	}

	void newStylePluginsWithATooSmallStructAreRefused()
	{
		qputenv("MPQDRAFT_TEST_STRUCT_SIZE", "8");
		QVERIFY(!loads(newStylePluginPath()));
	}

	// A plugin made for a later version of MPQDraft knows of more functions
	void newStylePluginsWithALargerStructAreAccepted()
	{
		qputenv("MPQDRAFT_TEST_STRUCT_SIZE", QByteArray::number((int)sizeof(MPQDRAFTPLUGIN2) + 16));
		QVERIFY(loads(newStylePluginPath()));
	}

	void newStylePluginsMissingARequiredFunctionAreRefused()
	{
		qputenv("MPQDRAFT_TEST_NO_INIT", "1");
		QVERIFY(!loads(newStylePluginPath()));
	}

	void newStylePluginsWithTheMostModulesAllowedWork()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(MAX_AUXILIARY_MODULES, 0, newStylePluginPath());
		QCOMPARE((int)modules.size(), MAX_AUXILIARY_MODULES + 1);
	}

	// The plugin keeps to the capacity it's given, and so fails
	void newStylePluginsWithTooManyModulesFail()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(MAX_AUXILIARY_MODULES + 1, 0, newStylePluginPath());
		QVERIFY(modules.empty());

		setModuleCounts(MAX_AUXILIARY_MODULES + 1, 0);
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QVERIFY(!manager.validateSelection({newStylePluginPath()}).valid);
	}

	// Module 0 is the plugin's own file
	void newStylePluginModulesWithIDZeroAreRefused()
	{
		qputenv("MPQDRAFT_TEST_MODULE_ID_ZERO", "1");
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(2, 0, newStylePluginPath());
		QVERIFY(modules.empty());
	}

	// MPQDraft refused them, not the plugin, so the plugin isn't asked why
	void modulesMPQDraftRefusesDoNotGiveThePluginsMessage()
	{
		qputenv("MPQDRAFT_TEST_MODULE_ID_ZERO", "1");
		setModuleCounts(2, 0);
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QVERIFY(!manager.getPluginModules(newStylePluginPath(), modules, errorMessage));
		QVERIFY2(!QString::fromStdString(errorMessage.text()).contains("No file chosen"), errorMessage.text().c_str());
	}

	void aPluginThatCantGiveItsModulesSaysWhy()
	{
		setModuleCounts(MAX_AUXILIARY_MODULES + 1, 0);
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QVERIFY(!manager.getPluginModules(newStylePluginPath(), modules, errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("No file chosen"), errorMessage.text().c_str());
	}

	void aPluginsMessageThatIsNotUTF8IsNotShown()
	{
		qputenv("MPQDRAFT_TEST_MESSAGE_NOT_UTF8", "1");
		setModuleCounts(MAX_AUXILIARY_MODULES + 1, 0);
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QVERIFY(!manager.getPluginModules(newStylePluginPath(), modules, errorMessage));
		QVERIFY2(!QString::fromStdString(errorMessage.text()).contains("No file"), errorMessage.text().c_str());
		bool bNotUtf8 = false;
		for (const CoreMessage& detail : errorMessage.details)
			bNotUtf8 = bNotUtf8 || detail.code == CoreMessageCode::PluginMessageNotUtf8;
		QVERIFY(bNotUtf8);
	}

	// An old-style plugin is asked for its modules only once it's ready, as
	// MPQDraftPlugin.h says, not each time the selection changes
	void anOldStylePluginIsAskedForItsModulesOnlyOnceReady()
	{
		Report report;
		setModuleCounts(2, 2);
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QVERIFY(manager.validateSelection({pluginPath()}, false).valid);
		QVERIFY(manager.validateSelection({pluginPath()}).valid);
		PluginManager::Preparation prepared;
		QVERIFY(manager.prepare({pluginPath()}, readinessFor({pluginPath()}), "", prepared));
		QCOMPARE((int)prepared.modules.size(), 3);
		QCOMPARE(report.value("plugin.modules.beforeready"), QString("(not reported)"));
	}

	// Too many is still found, once they're asked for
	void anOldStylePluginWithTooManyModulesIsRefusedWhenPrepared()
	{
		setModuleCounts(MAX_AUXILIARY_MODULES + 1, MAX_AUXILIARY_MODULES + 1);
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		PluginManager::Preparation prepared;
		QVERIFY(!manager.prepare({pluginPath()}, readinessFor({pluginPath()}), "", prepared));
	}

	// They're for the plugin's settings
	void newStylePluginModulesWithReservedIDsAreRefused()
	{
		qputenv("MPQDRAFT_TEST_FIRST_MODULE_ID", "0xFFFF0000");
		QVERIFY(modulesWithCounts(2, 0, newStylePluginPath()).empty());
		qputenv("MPQDRAFT_TEST_FIRST_MODULE_ID", "0xFFFEFFFF");
		QCOMPARE((int)modulesWithCounts(2, 0, newStylePluginPath()).size(), 3);
	}

	// Cutting the name off would name a different file
	void newStylePluginModulesWithUnterminatedNamesAreRefused()
	{
		qputenv("MPQDRAFT_TEST_UNTERMINATED", "1");
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(1, 0, newStylePluginPath());
		QVERIFY(modules.empty());
	}

	// --- Readiness ----------------------------------------------------------

	// --- Readiness ----------------------------------------------------------

	void pluginsAreToldWhatTheyAreUsedWith()
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));

		PluginManager::ReadinessInput input = readinessFor({pluginPath(), newStylePluginPath()});
		input.game = "starcraft";
		input.targetPath = "C:\\Games\\StarCraft.exe";
		input.mpqs = {"C:\\Mods\\low.mpq", "C:\\Mods\\high.mpq"};
		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(manager.checkReadiness(input, messages));
		QVERIFY(messages.empty());

		QCOMPARE(report.value("ready.game"), QString("starcraft"));
		QCOMPARE(report.value("ready.target"), QString("C:\\Games\\StarCraft.exe"));
		QCOMPARE(report.value("ready.version"), QString(""));  // No such file
		QCOMPARE(report.value("ready.flags"), QString("0"));
		QCOMPARE(report.value("ready.mpqs"), QString("C:\\Mods\\low.mpq|C:\\Mods\\high.mpq"));
		QCOMPARE(report.value("ready.plugins"), QString(":Test plugin:|org.mpqdraft.test2:Test plugin 2:2.0"));
	}

	void nothingKnownIsEmpty()
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(manager.checkReadiness(readinessFor({newStylePluginPath()}), messages));
		QCOMPARE(report.value("ready.game"), QString(""));
		QCOMPARE(report.value("ready.target"), QString(""));
		QCOMPARE(report.value("ready.mpqs"), QString(""));
	}

	void SEMPQsAndTheCommandLineAreFlagged()
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		PluginManager::ReadinessInput input = readinessFor({newStylePluginPath()});
		input.forSEMPQ = true;
		input.noUI = true;
		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(manager.checkReadiness(input, messages));
		QCOMPARE(report.value("ready.flags"), QString::number(MPQDRAFT_READY_SEMPQ | MPQDRAFT_READY_NO_UI));
	}

	// MPQDraftDLL.dll has version information, as a game's program would
	void theGamesVersionIsReadFromItsProgram()
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		PluginManager::ReadinessInput input = readinessFor({newStylePluginPath()});
		input.targetPath = pluginPath("MPQDraftDLL.dll");
		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(manager.checkReadiness(input, messages));
		QCOMPARE(report.value("ready.version"), QString("%1.%2.%3.%4").arg(VER_MAJOR).arg(VER_MINOR).arg(VER_PATCH).arg(VER_BUILD));
	}

	// --- Failing to give modules ----------------------------------------------

	static bool modulesOrError(const std::string& path, std::vector<MPQDRAFTPLUGINMODULE>& modules, CoreMessage& error)
	{
		PluginManager manager;
		CoreMessage errorMessage;
		if (!manager.addPlugin(path, errorMessage))
			qFatal("Could not add the plugin: %s", errorMessage.text().c_str());
		return manager.getPluginModules(path, modules, error);
	}

	void aPluginsModulesCanBeGot()
	{
		setModuleCounts(2, 2);
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		QVERIFY2(modulesOrError(newStylePluginPath(), modules, error), error.text().c_str());
		QCOMPARE((int)modules.size(), 3);
		QVERIFY(modulesOrError(pluginPath(), modules, error));
		QCOMPARE((int)modules.size(), 6);
	}

	// Only the plugin's own file is run in the game. A data file run as a plugin
	// would fail to load, and the game would close.
	void anOldStylePluginsModulesAreNeverRun()
	{
		qputenv("MPQDRAFT_TEST_EXECUTE_MODULES", "1");
		setModuleCounts(2, 2);
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		QVERIFY2(modulesOrError(pluginPath(), modules, error), error.text().c_str());
		QCOMPARE((int)modules.size(), 3);
		QVERIFY(modules[0].bExecute);
		QVERIFY(!modules[1].bExecute);
		QVERIFY(!modules[2].bExecute);
	}

	// The plugin would be missing its files in the game
	void aFailedGetModulesIsAnError()
	{
		setModuleCounts(MAX_AUXILIARY_MODULES + 1, 0);
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		QVERIFY(!modulesOrError(newStylePluginPath(), modules, error));
		QVERIFY(modules.empty());
		QVERIFY2(QString::fromStdString(error.text()).contains("files"), error.text().c_str());
		// TestPlugin2's own message
		QVERIFY2(QString::fromStdString(error.text()).contains("No file chosen"), error.text().c_str());
	}

	// In 2009 this stopped the patch, as the plugin would be missing its files
	void anOldStylePluginFailingToCountItsModulesIsAnError()
	{
		qputenv("MPQDRAFT_TEST_COUNT_FAILS", "1");
		setModuleCounts(2, 2);
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		QVERIFY(!modulesOrError(pluginPath(), modules, error));
		QVERIFY(modules.empty());
		QVERIFY2(QString::fromStdString(error.text()).contains("files"), error.text().c_str());
	}

	void unusableModulesAreAnError()
	{
		qputenv("MPQDRAFT_TEST_MODULE_ID_ZERO", "1");
		setModuleCounts(1, 0);
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		QVERIFY(!modulesOrError(newStylePluginPath(), modules, error));
		QVERIFY(!error.empty());
	}

	// A file is found by its number, in the game and when a SEMPQ unpacks it, so
	// of two with the same number, one would be taken for the other
	void modulesWithTheSameIDAreAnError_data()
	{
		QTest::addColumn<QString>("plugin");
		QTest::newRow("old style") << QString::fromStdString(pluginPath());
		QTest::newRow("new style") << QString::fromStdString(newStylePluginPath());
	}

	void modulesWithTheSameIDAreAnError()
	{
		QFETCH(QString, plugin);
		qputenv("MPQDRAFT_TEST_SAME_MODULE_IDS", "1");
		setModuleCounts(2, 2);
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		QVERIFY(!modulesOrError(plugin.toStdString(), modules, error));
		QVERIFY(modules.empty());
		QVERIFY2(QString::fromStdString(error.text()).contains("same number (1)"), error.text().c_str());
	}

	// The same file given twice can't be taken for another, and old-style
	// plugins have always been allowed it
	void aModuleGivenTwiceIsKeptOnce_data()
	{
		QTest::addColumn<QString>("plugin");
		QTest::newRow("old style") << QString::fromStdString(pluginPath());
		QTest::newRow("new style") << QString::fromStdString(newStylePluginPath());
	}

	void aModuleGivenTwiceIsKeptOnce()
	{
		QFETCH(QString, plugin);
		qputenv("MPQDRAFT_TEST_SAME_MODULE_IDS", "1");
		qputenv("MPQDRAFT_TEST_SAME_MODULE_FILES", "1");
		setModuleCounts(3, 3);
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		QVERIFY2(modulesOrError(plugin.toStdString(), modules, error), error.text().c_str());
		QCOMPARE((int)modules.size(), 2);
		QCOMPARE(modules[1].dwModuleID, (DWORD)1);
	}

	// One module with that number is fine
	void aSingleModuleWithAnIDIsNotTakenForTwo()
	{
		qputenv("MPQDRAFT_TEST_SAME_MODULE_IDS", "1");
		setModuleCounts(1, 1);
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		QVERIFY2(modulesOrError(pluginPath(), modules, error), error.text().c_str());
		QCOMPARE((int)modules.size(), 2);
	}

	// Number 0 is the plugin's own file, which is what the game would get
	void anOldStylePluginsModuleWithIDZeroIsAnError()
	{
		qputenv("MPQDRAFT_TEST_MODULE_ID_ZERO", "1");
		setModuleCounts(2, 2);
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		QVERIFY(!modulesOrError(pluginPath(), modules, error));
		QVERIFY(modules.empty());
		QVERIFY2(QString::fromStdString(error.text()).contains("number 0"), error.text().c_str());
	}

	// Without the reason, the plugin's own file is all that's given
	void modulesThatCannotBeToldApartAreLeftOut()
	{
		qputenv("MPQDRAFT_TEST_SAME_MODULE_IDS", "1");
		QVERIFY(modulesWithCounts(2, 2).empty());
	}

	// More than it said it has
	void oldStylePluginsGivingTooManyModulesAreAnError()
	{
		setModuleCounts(2, 20);
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		CoreMessage error;
		QVERIFY(!modulesOrError(pluginPath(), modules, error));
		QVERIFY(QString::fromStdString(error.text()).contains("files"));
	}

	// A plugin may ship a DLL of its own beside it, which MPQDraft's folder doesn't have
	void aPluginsOwnDLLsAreFoundBesideIt()
	{
		QVERIFY(loads(pluginPath("helped/TestPluginHelped.dll")));
	}

	// --- Compatibility ------------------------------------------------------

	static PluginManager::Compatibility compatibility(const std::string& path, const std::string& game,
		const std::string& program = std::string(), bool loadIfNeeded = false)
	{
		PluginManager manager;
		CoreMessage errorMessage;
		if (!manager.addPlugin(path, errorMessage))
			qFatal("Could not add the plugin: %s", errorMessage.text().c_str());
		PluginManager::ReadinessInput input;
		input.game = game;
		return manager.checkCompatibility(path, input.gamesItMayBe(), program, loadIfNeeded);
	}

	// Reign of Chaos and The Frozen Throne share War3.exe, so it isn't known which it is
	void aPluginForNeitherOfAProgramsGamesIsntForIt()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		const std::string path = pluginPath("TestPluginDiablo.dll");
		QVERIFY(manager.addPlugin(path, errorMessage));
		PluginManager::ReadinessInput input;
		input.setProgram("C:\\Games\\Warcraft III\\War3.exe");
		QVERIFY(input.game.empty());
		QVERIFY(!manager.checkCompatibility(path, input.gamesItMayBe(), std::string(), false).compatible);

		// Either of them would do
		QVERIFY(manager.checkCompatibility(path, {"warcraft3", "diablo2"}, std::string(), false).compatible);
	}

	void aPluginIsForTheGamesItLists()
	{
		QVERIFY(compatibility(pluginPath("TestPluginDiablo.dll"), "diablo2").compatible);
	}

	void aPluginIsntForOtherGames()
	{
		const PluginManager::Compatibility result = compatibility(pluginPath("TestPluginDiablo.dll"), "starcraft");
		QVERIFY(!result.compatible);
		QVERIFY(!result.refusesProgram);
		QCOMPARE((int)result.otherGames.size(), 1);
		QCOMPARE(QString::fromStdString(result.otherGames[0]), QString("Diablo II"));
	}

	// It could be any game
	void anUnknownGameIsntChecked()
	{
		QVERIFY(compatibility(pluginPath("TestPluginDiablo.dll"), "").compatible);
	}

	// The command line showed a number MPQDraft made up for new-style plugins,
	// which --plugin-option and other plugins' descriptions don't take
	void aNewStylePluginIsKnownByTheIDInItsDescription()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		QCOMPARE(QString::fromStdString(manager.getPluginInfo(newStylePluginPath())->idText()), QString("org.mpqdraft.test2"));
	}

	void anOldStylePluginIsKnownByItsNumber()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QCOMPARE(QString::fromStdString(manager.getPluginInfo(pluginPath())->idText()), QString("0x54455354"));
	}

	void pluginsWithoutGamesAreForAny()
	{
		QVERIFY(compatibility(newStylePluginPath(), "starcraft").compatible);
		QVERIFY(compatibility(pluginPath(), "starcraft").compatible);
	}

	// Old-style plugins are loaded when they're added
	void aPluginCanRefuseTheProgram()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		const PluginManager::Compatibility result = compatibility(pluginPath(), "starcraft", "C:\\Games\\StarCraft.exe");
		QVERIFY(!result.compatible);
		QVERIFY(result.refusesProgram);
		QVERIFY(compatibility(pluginPath(), "starcraft").compatible);
	}

	// Users were told a plugin can't be used, but not why (such as the game being the wrong version)
	void aPluginSaysWhyItRefusesTheProgram()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		const PluginManager::Compatibility result = compatibility(newStylePluginPath(), "starcraft", "C:\\Games\\StarCraft.exe", true);
		QVERIFY(result.refusesProgram);
		QCOMPARE(QString::fromStdString(result.refusal.text()), QString("Wrong game version"));
	}

	// Only errors say why, so the warning it reports along with it isn't the reason
	void onlyErrorsAreAReasonForRefusing()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		const PluginManager::Compatibility result = compatibility(newStylePluginPath(), "starcraft", "C:\\Games\\StarCraft.exe", true);
		QVERIFY2(!QString::fromStdString(result.refusal.text()).contains("Partly tested"), result.refusal.text().c_str());
	}

	void aPluginThatRefusesWithoutSayingWhyHasNoReason()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		qputenv("MPQDRAFT_TEST_NO_MESSAGE", "1");
		const PluginManager::Compatibility result = compatibility(newStylePluginPath(), "starcraft", "C:\\Games\\StarCraft.exe", true);
		QVERIFY(result.refusesProgram);
		QVERIFY(result.refusal.empty());
	}

	void aReasonForRefusingThatIsNotUTF8IsNotShown()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		qputenv("MPQDRAFT_TEST_MESSAGE_NOT_UTF8", "1");
		const PluginManager::Compatibility result = compatibility(newStylePluginPath(), "starcraft", "C:\\Games\\StarCraft.exe", true);
		QCOMPARE(result.refusal.code, CoreMessageCode::PluginMessageNotUtf8);
	}

	// Old-style plugins can't say why
	void anOldStylePluginsRefusalHasNoReason()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		const PluginManager::Compatibility result = compatibility(pluginPath(), "starcraft", "C:\\Games\\StarCraft.exe");
		QVERIFY(result.refusesProgram);
		QVERIFY(result.refusal.empty());
	}

	void newStylePluginsArentRunOnlyToCheck()
	{
		qputenv("MPQDRAFT_TEST_CANT_PATCH", "1");
		Report report;
		QVERIFY(compatibility(newStylePluginPath(), "starcraft", "C:\\Games\\StarCraft.exe").compatible);
		QVERIFY(!report.pluginRan());
		QVERIFY(compatibility(newStylePluginPath(), "starcraft", "C:\\Games\\StarCraft.exe", true).refusesProgram);
	}

	// --- Settings -----------------------------------------------------------

	static std::string requiredPluginPath()
	{
		return pluginPath("TestPluginRequired.dll");
	}

	// Asks the plugin if it's ready with these settings, and returns what it was told
	static QString settingsToldWith(const PluginManager::SettingValues& given, bool* lpbReady = nullptr,
		std::vector<PluginManager::ReadinessMessage>* lpMessages = nullptr, const std::string& path = newStylePluginPath())
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		if (!manager.addPlugin(path, errorMessage))
			qFatal("Could not add the plugin: %s", errorMessage.text().c_str());
		PluginManager::ReadinessInput input = readinessFor({path});
		input.settings[path] = given;
		std::vector<PluginManager::ReadinessMessage> messages;
		const bool bReady = manager.checkReadiness(input, messages);
		if (lpbReady)
			*lpbReady = bReady;
		if (lpMessages)
			*lpMessages = messages;
		return report.value("ready.settings");
	}

	// A file that exists, in a temporary folder
	static QString existingFile(const QTemporaryDir& dir, const QString& name)
	{
		const QString path = QDir::toNativeSeparators(dir.filePath(name));
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a file");
		return path;
	}

	void pluginsAreToldTheirSettingsWhenAskedIfReady()
	{
		bool bReady = false;
		QCOMPARE(settingsToldWith({{"player", "Zeratul"}, {"fast", "1"}, {"quality", "low"}}, &bReady),
			QString("mod_file=|player=Zeratul|fast=1|quality=low"));
		QVERIFY(bReady);
	}

	void settingsNotGivenGetTheirDefaults()
	{
		QCOMPARE(settingsToldWith({}), QString("mod_file=|player=Raynor|fast=0|quality=high"));
	}

	void yesAndNoBecomeOneAndZero()
	{
		QCOMPARE(settingsToldWith({{"fast", "yes"}}), QString("mod_file=|player=Raynor|fast=1|quality=high"));
		QCOMPARE(settingsToldWith({{"fast", "no"}}), QString("mod_file=|player=Raynor|fast=0|quality=high"));
	}

	void aFileSettingIsGivenItsFullPath()
	{
		QTemporaryDir dir;
		const QString file = existingFile(dir, "mod.mpq");
		QCOMPARE(settingsToldWith({{"mod_file", file.toStdString()}}), "mod_file=" + file + "|player=Raynor|fast=0|quality=high");
	}

	// Each problem is an error, and the plugin isn't asked with values it doesn't expect
	void invalidSettingsAreErrors_data()
	{
		QTest::addColumn<QString>("name");
		QTest::addColumn<QString>("value");
		QTest::addColumn<QString>("inError");

		QTest::newRow("not a choice") << "quality" << "medium" << "Quality";
		QTest::newRow("not yes or no") << "fast" << "maybe" << "Fast";
		QTest::newRow("several lines") << "player" << "Raynor\nKerrigan" << "Player";
		QTest::newRow("missing file") << "mod_file" << "C:\\No such folder\\mod.mpq" << "Mod file";
		QTest::newRow("no such setting") << "colour" << "red" << "colour";
	}

	void invalidSettingsAreErrors()
	{
		QFETCH(QString, name);
		QFETCH(QString, value);
		QFETCH(QString, inError);

		bool bReady = true;
		std::vector<PluginManager::ReadinessMessage> messages;
		QCOMPARE(settingsToldWith({{name.toStdString(), value.toStdString()}}, &bReady, &messages), QString("(not reported)"));
		QVERIFY(!bReady);
		QCOMPARE((int)messages.size(), 1);
		QVERIFY(messages[0].error);
		QCOMPARE(QString::fromStdString(messages[0].pluginName), QString("Test plugin 2"));
		QVERIFY2(QString::fromStdString(messages[0].text.text()).contains(inError), messages[0].text.text().c_str());
	}

	void aFileMustHaveOneOfTheExtensionsGiven()
	{
		QTemporaryDir dir;
		bool bReady = true;
		std::vector<PluginManager::ReadinessMessage> messages;
		settingsToldWith({{"mod_file", existingFile(dir, "mod.txt").toStdString()}}, &bReady, &messages);
		QVERIFY(!bReady);
		QVERIFY(QString::fromStdString(messages.at(0).text.text()).contains(".mpq"));

		// In any case
		QVERIFY(!settingsToldWith({{"mod_file", existingFile(dir, "MOD.SCX").toStdString()}}).startsWith("("));
	}

	// --- Output settings, a file the plugin writes ---------------------------

	static std::string relatedPluginPath()
	{
		return pluginPath("TestPluginRelated.dll");
	}

	// Asks TestPluginRelated if it's ready with its output setting at this value, for this program
	static QString outputToldWith(const std::string& value, const std::string& program, bool bSEMPQ,
		bool* lpbReady, std::vector<PluginManager::ReadinessMessage>* lpMessages)
	{
		Report report;
		PluginManager manager;
		CoreMessage errorMessage;
		if (!manager.addPlugin(relatedPluginPath(), errorMessage))
			qFatal("Could not add the plugin: %s", errorMessage.text().c_str());
		PluginManager::ReadinessInput input = readinessFor({relatedPluginPath()});
		input.targetPath = program;
		input.forSEMPQ = bSEMPQ;
		input.settings[relatedPluginPath()] = {{"log", value}};
		*lpbReady = manager.checkReadiness(input, *lpMessages);
		return report.value("ready.settings");
	}

	void anOutputFileWithoutAFolderIsInTheGamesFolder()
	{
		QCOMPARE(QString::fromStdString(ResolveOutputSetting("a.log", "C:\\Games\\StarCraft.exe")), QString("C:\\Games\\a.log"));
		QCOMPARE(QString::fromStdString(ResolveOutputSetting("logs\\a.log", "C:\\Games\\StarCraft.exe")), QString("C:\\Games\\logs\\a.log"));
		QCOMPARE(QString::fromStdString(ResolveOutputSetting("D:\\a.log", "C:\\Games\\StarCraft.exe")), QString("D:\\a.log"));
		QCOMPARE(QString::fromStdString(ResolveOutputSetting("\\\\server\\a.log", "C:\\Games\\StarCraft.exe")), QString("\\\\server\\a.log"));
		QCOMPARE(QString::fromStdString(ResolveOutputSetting("", "C:\\Games\\StarCraft.exe")), QString(""));
		// Where the game isn't known, it's as given
		QCOMPARE(QString::fromStdString(ResolveOutputSetting("a.log", "")), QString("a.log"));
	}

	void aPluginIsToldItsOutputFileInTheGamesFolder()
	{
		QTemporaryDir dir;
		const QString game = QDir::toNativeSeparators(dir.filePath("Game.exe"));
		bool bReady = false;
		std::vector<PluginManager::ReadinessMessage> messages;
		QCOMPARE(outputToldWith("related.log", game.toStdString(), false, &bReady, &messages),
			"log=" + QDir::toNativeSeparators(dir.filePath("related.log")));
		QVERIFY(bReady);
		QVERIFY(messages.empty());
	}

	// Rather than in the game, after it has started
	void anOutputFilesFolderMustExist()
	{
		bool bReady = true;
		std::vector<PluginManager::ReadinessMessage> messages;
		outputToldWith("C:\\No such folder\\related.log", "C:\\Games\\Game.exe", false, &bReady, &messages);
		QVERIFY(!bReady);
		QCOMPARE((int)messages.size(), 1);
		QVERIFY2(QString::fromStdString(messages[0].text.text()).contains("Log"), messages[0].text.text().c_str());
		QVERIFY2(QString::fromStdString(messages[0].text.text()).contains("No such folder"), messages[0].text.text().c_str());
	}

	void anOutputFileMustHaveOneOfTheExtensionsGiven()
	{
		bool bReady = true;
		std::vector<PluginManager::ReadinessMessage> messages;
		outputToldWith("related.txt", "C:\\Games\\Game.exe", false, &bReady, &messages);
		QVERIFY(!bReady);
		QVERIFY2(QString::fromStdString(messages.at(0).text.text()).contains(".log"), messages.at(0).text.text().c_str());
	}

	// Players' computers may not have the folder, which MpqFileLister warned of itself
	void aSEMPQsOutputFileWithAFolderIsWarnedOf()
	{
		bool bReady = false;
		std::vector<PluginManager::ReadinessMessage> messages;
		QCOMPARE(outputToldWith("C:\\Logs\\related.log", "", true, &bReady, &messages), QString("log=C:\\Logs\\related.log"));
		QVERIFY(bReady);
		QCOMPARE((int)messages.size(), 1);
		QVERIFY(!messages[0].error);
		QVERIFY2(QString::fromStdString(messages[0].text.text()).contains("Log"), messages[0].text.text().c_str());
	}

	// The game's folder is the player's, so it's given as it is
	void aSEMPQsOutputFileWithoutAFolderIsAsGiven()
	{
		bool bReady = false;
		std::vector<PluginManager::ReadinessMessage> messages;
		QCOMPARE(outputToldWith("related.log", "C:\\Games\\Game.exe", true, &bReady, &messages), QString("log=related.log"));
		QVERIFY(bReady);
		QVERIFY(messages.empty());
	}

	// It's written, not read, so it isn't packed into SEMPQs
	void anOutputFileIsntAModule()
	{
		QTemporaryDir temp;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(relatedPluginPath(), errorMessage));
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QVERIFY2(manager.getSettingModules(relatedPluginPath(), {{"log", "related.log"}},
			QDir::toNativeSeparators(temp.path()).toStdString(), modules, errorMessage), errorMessage.text().c_str());
		QCOMPARE((int)modules.size(), 1);
		QCOMPARE(readFile(modules[0].szModuleFileName), QString("log=related.log\n"));
	}

	void aRequiredSettingNeedsAValue()
	{
		bool bReady = true;
		std::vector<PluginManager::ReadinessMessage> messages;
		settingsToldWith({}, &bReady, &messages, requiredPluginPath());
		QVERIFY(!bReady);
		QCOMPARE((int)messages.size(), 1);
		QVERIFY(QString::fromStdString(messages[0].text.text()).contains("Mod file"));

		QTemporaryDir dir;
		QVERIFY(!settingsToldWith({{"mod_file", existingFile(dir, "anything.dat").toStdString()}}, &bReady, nullptr, requiredPluginPath()).startsWith("("));
		QVERIFY(bReady);
	}

	static QString readFile(const char* lpszPath)
	{
		QFile file(QString::fromLocal8Bit(lpszPath));
		return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString("(missing)");
	}

	// The settings reach the game as modules: the values in one, and each file in one of its own
	void settingsBecomeModules()
	{
		QTemporaryDir files, temp;
		const QString modFile = existingFile(files, "mod.mpq");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		const uint32_t dwPluginID = manager.getPluginInfo(newStylePluginPath())->dwPluginID;

		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QVERIFY2(manager.getSettingModules(newStylePluginPath(), {{"player", "Zeratul"}, {"mod_file", modFile.toStdString()}},
			QDir::toNativeSeparators(temp.path()).toStdString(), modules, errorMessage), errorMessage.text().c_str());
		QCOMPARE((int)modules.size(), 2);

		QCOMPARE(modules[0].dwComponentID, dwPluginID);
		QCOMPARE(modules[0].dwModuleID, (DWORD)SETTINGS_VALUES_MODULE_ID);
		QVERIFY(!modules[0].bExecute);
		QVERIFY(QString::fromLocal8Bit(modules[0].szModuleFileName).startsWith(QDir::toNativeSeparators(temp.path())));
		QCOMPARE(readFile(modules[0].szModuleFileName), QString("player=Zeratul\nfast=0\nquality=high\n"));

		QCOMPARE(modules[1].dwComponentID, dwPluginID);
		QCOMPARE(modules[1].dwModuleID, (DWORD)settingFileModuleID(0));
		QVERIFY(!modules[1].bExecute);
		QCOMPARE(QString::fromLocal8Bit(modules[1].szModuleFileName), modFile);
	}

	void aFileSettingWithoutAFileHasNoModule()
	{
		QTemporaryDir temp;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QVERIFY(manager.getSettingModules(newStylePluginPath(), {}, QDir::toNativeSeparators(temp.path()).toStdString(), modules, errorMessage));
		QCOMPARE((int)modules.size(), 1);
	}

	// It would be written to whatever folder MPQDraft is in, and stay there
	void settingsNeedAFolderForTheirFile()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QVERIFY(!manager.getSettingModules(newStylePluginPath(), {}, "", modules, errorMessage));
		QCOMPARE(errorMessage.code, CoreMessageCode::NoTempFolder);
		QVERIFY(modules.empty());
	}

	void invalidSettingsGiveNoModules()
	{
		QTemporaryDir temp;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QVERIFY(!manager.getSettingModules(newStylePluginPath(), {{"fast", "maybe"}}, QDir::toNativeSeparators(temp.path()).toStdString(), modules, errorMessage));
		QVERIFY(QString::fromStdString(errorMessage.text()).contains("Fast"));
		QVERIFY(modules.empty());
	}

	void oldStylePluginsHaveNoSettingModules()
	{
		QTemporaryDir temp;
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QVERIFY(manager.getSettingModules(pluginPath(), {}, QDir::toNativeSeparators(temp.path()).toStdString(), modules, errorMessage));
		QVERIFY(modules.empty());
	}

	// As on the command line
	static bool assign(const std::vector<std::string>& plugins, const std::vector<std::string>& options,
		std::map<std::string, PluginManager::SettingValues>& settings, CoreMessage& error)
	{
		PluginManager manager;
		CoreMessage errorMessage;
		for (const std::string& plugin : plugins)
		{
			if (!manager.addPlugin(plugin, errorMessage))
				qFatal("Could not add the plugin: %s", errorMessage.text().c_str());
		}
		return manager.assignSettingOptions(plugins, options, settings, error);
	}

	void optionsGoToThePluginWithThatSetting()
	{
		std::map<std::string, PluginManager::SettingValues> settings;
		CoreMessage error;
		QVERIFY2(assign({pluginPath(), newStylePluginPath()}, {"player=Zeratul", "fast=yes", "quality=a=b"}, settings, error), error.text().c_str());
		QCOMPARE((int)settings.size(), 1);
		const PluginManager::SettingValues& values = settings[newStylePluginPath()];
		QCOMPARE(QString::fromStdString(values.at("player")), QString("Zeratul"));
		QCOMPARE(QString::fromStdString(values.at("fast")), QString("yes"));
		QCOMPARE(QString::fromStdString(values.at("quality")), QString("a=b"));
	}

	void anOptionCanNameItsPlugin()
	{
		std::map<std::string, PluginManager::SettingValues> settings;
		CoreMessage error;
		QVERIFY2(assign({newStylePluginPath(), requiredPluginPath()}, {"org.mpqdraft.required:mod_file=C:\\mod.mpq"}, settings, error), error.text().c_str());
		QCOMPARE(QString::fromStdString(settings[requiredPluginPath()].at("mod_file")), QString("C:\\mod.mpq"));
		QVERIFY(settings[newStylePluginPath()].empty());
	}

	void anOptionSeveralPluginsHaveMustNameItsPlugin()
	{
		std::map<std::string, PluginManager::SettingValues> settings;
		CoreMessage error;
		QVERIFY(!assign({newStylePluginPath(), requiredPluginPath()}, {"mod_file=C:\\mod.mpq"}, settings, error));
		QVERIFY2(QString::fromStdString(error.text()).contains("org.mpqdraft.required:mod_file"), error.text().c_str());
	}

	void optionsNoPluginHasAreRefused()
	{
		std::map<std::string, PluginManager::SettingValues> settings;
		CoreMessage error;
		QVERIFY(!assign({newStylePluginPath()}, {"colour=red"}, settings, error));
		QVERIFY(QString::fromStdString(error.text()).contains("colour"));
		QVERIFY(!assign({newStylePluginPath()}, {"org.example.other:player=Zeratul"}, settings, error));
		QVERIFY(QString::fromStdString(error.text()).contains("org.example.other"));
		QVERIFY(!assign({newStylePluginPath()}, {"org.mpqdraft.test2:colour=red"}, settings, error));
	}

	void optionsNeedAnEqualsSign()
	{
		std::map<std::string, PluginManager::SettingValues> settings;
		CoreMessage error;
		QVERIFY(!assign({newStylePluginPath()}, {"player"}, settings, error));
		QVERIFY(QString::fromStdString(error.text()).contains("player"));
	}

	void anOptionGivenTwiceIsRefused()
	{
		std::map<std::string, PluginManager::SettingValues> settings;
		CoreMessage error;
		QVERIFY(!assign({newStylePluginPath()}, {"player=A", "org.mpqdraft.test2:player=B"}, settings, error));
		QVERIFY(QString::fromStdString(error.text()).contains("player"));
	}

	void relativeFilesAreFromTheCurrentFolder()
	{
		std::map<std::string, PluginManager::SettingValues> settings;
		CoreMessage error;
		QVERIFY(assign({newStylePluginPath()}, {"mod_file=mods/mod.mpq", "player=mods/mod.mpq"}, settings, error));
		const QString expected = QDir::toNativeSeparators(QDir::current().absoluteFilePath("mods/mod.mpq"));
		QCOMPARE(QString::fromStdString(settings[newStylePluginPath()].at("mod_file")), expected);
		QCOMPARE(QString::fromStdString(settings[newStylePluginPath()].at("player")), QString("mods/mod.mpq"));
	}

	void oldStylePluginsHaveNoSettings()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		std::vector<std::pair<std::string, std::string>> values;
		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(manager.resolveSettings(pluginPath(), {}, values, messages));
		QVERIFY(values.empty());
		QVERIFY(!manager.resolveSettings(pluginPath(), {{"anything", "1"}}, values, messages));
		QCOMPARE((int)messages.size(), 1);
	}

	void pluginsCanReportErrors()
	{
		qputenv("MPQDRAFT_TEST_NOT_READY", "1");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));

		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(!manager.checkReadiness(readinessFor({newStylePluginPath()}), messages));
		QCOMPARE((int)messages.size(), 1);
		QVERIFY(messages[0].error);
		QCOMPARE(QString::fromStdString(messages[0].pluginName), QString("Test plugin 2"));
		QCOMPARE(QString::fromStdString(messages[0].text.text()), QString("No file chosen"));
	}

	// It's cut off at 4096 bytes, before a letter that wouldn't fit, rather than replaced
	void aLongMessageIsCutOffBetweenLetters()
	{
		qputenv("MPQDRAFT_TEST_LONG_WARNING", "1");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));

		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(manager.checkReadiness(readinessFor({newStylePluginPath()}), messages));
		QCOMPARE((int)messages.size(), 1);
		QCOMPARE(QString::fromStdString(messages[0].text.text()), QString(4095, 'a'));
	}

	void warningsDontStopThePlugin()
	{
		qputenv("MPQDRAFT_TEST_WARN", "1");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));

		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(manager.checkReadiness(readinessFor({newStylePluginPath()}), messages));
		QCOMPARE((int)messages.size(), 2);
		QVERIFY(!messages[0].error);
		QCOMPARE(QString::fromStdString(messages[0].text.text()), QString("Untested game version"));
		QCOMPARE(QString::fromStdString(messages[1].text.text()), QString::fromUtf8("Caf\xC3\xA9"));
	}

	void everyPluginIsAsked()
	{
		qputenv("MPQDRAFT_TEST_NOT_READY", "1");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));

		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(!manager.checkReadiness(readinessFor({pluginPath(), newStylePluginPath()}), messages));
		QCOMPARE((int)messages.size(), 2);
		QCOMPARE(QString::fromStdString(messages[0].pluginName), QString("Test plugin"));
		QCOMPARE(QString::fromStdString(messages[1].pluginName), QString("Test plugin 2"));
	}

	// A plugin can only report while it's asked, through the context it was
	// given then: not through one it kept, while another plugin is asked
	void aPluginCantReportThroughAnotherPluginsContext()
	{
		QTemporaryDir dir;
		const std::string first = QDir::toNativeSeparators(dir.filePath("First.dll")).toStdString();
		const std::string second = QDir::toNativeSeparators(dir.filePath("Second.dll")).toStdString();
		QVERIFY(QFile::copy(QString::fromStdString(newStylePluginPath()), QString::fromStdString(first)));
		QVERIFY(QFile::copy(QString::fromStdString(newStylePluginPath()), QString::fromStdString(second)));
		qputenv("MPQDRAFT_TEST_LATE_REPORT", "1");

		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(first, errorMessage));
		QVERIFY(manager.addPlugin(second, errorMessage));
		std::vector<PluginManager::ReadinessMessage> messages;
		const bool ready = manager.checkReadiness(readinessFor({first, second}), messages);
		// Both were asked, the second after the first had kept its context
		char szKept[32] = "";
		QVERIFY(GetEnvironmentVariableA("MPQDRAFT_TEST_READY_CONTEXT", szKept, sizeof(szKept)));
		SetEnvironmentVariableA("MPQDRAFT_TEST_READY_CONTEXT", NULL);

		QStringList texts;
		for (const PluginManager::ReadinessMessage& message : messages)
			texts << QString::fromStdString(message.text.text());
		QCOMPARE(texts, QStringList());
		QVERIFY(ready);
	}

	// Old-style plugins can only say whether they're ready
	void oldStylePluginsThatArentReadyGetAGeneralError()
	{
		qputenv("MPQDRAFT_TEST_NOT_READY", "1");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));

		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(!manager.checkReadiness(readinessFor({pluginPath()}), messages));
		QCOMPARE((int)messages.size(), 1);
		QVERIFY(messages[0].error);
		QVERIFY(!messages[0].text.empty());
	}

	void pluginsAreReadyByDefault()
	{
		qputenv("MPQDRAFT_TEST_NO_CHECK", "1");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));

		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(manager.checkReadiness(readinessFor({pluginPath(), newStylePluginPath()}), messages));
		QVERIFY(messages.empty());
	}

	// --- Text ---------------------------------------------------------------

	// Names are kept in UTF-8, whichever style the plugin is
	void oldStylePluginNamesAreConvertedToUTF8()
	{
		if (GetACP() != 1252)
			QSKIP("The test plugin's name is in code page 1252");

		qputenv("MPQDRAFT_TEST_TEXT", "latin");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QCOMPARE(QString::fromStdString(manager.getPluginInfo(pluginPath())->strPluginName),
			QString::fromUtf8("Test plugin\xC3\xA9"));
	}

	// The patcher uses the system code page
	void newStyleModuleFileNamesAreConvertedFromUTF8()
	{
		if (GetACP() != 1252)
			QSKIP("Expects code page 1252");

		qputenv("MPQDRAFT_TEST_TEXT", "latin");
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(1, 0, newStylePluginPath());
		QCOMPARE((int)modules.size(), 2);
		QCOMPARE(QByteArray(modules[1].szModuleFileName), QByteArray("module\xE9" "1.dat"));
	}

	void newStyleModuleFileNamesTheSystemCantUseAreRefused()
	{
		if (GetACP() != 1252)
			QSKIP("Expects code page 1252, which has no Cyrillic letters");

		qputenv("MPQDRAFT_TEST_TEXT", "cyrillic");
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(1, 0, newStylePluginPath());
		QVERIFY(modules.empty());
	}

	void newStylePluginsAreToldAboutMPQDraft()
	{
		QTemporaryDir dir;
		const QString reportPath = dir.filePath("report.txt");
		qputenv("MPQDRAFT_TEST_REPORT", QDir::toNativeSeparators(reportPath).toLocal8Bit());
		QVERIFY(loads(newStylePluginPath()));
		qunsetenv("MPQDRAFT_TEST_REPORT");

		QFile report(reportPath);
		QVERIFY(report.open(QIODevice::ReadOnly | QIODevice::Text));
		const QString lines = QString::fromLatin1(report.readAll());
		const int version = VER_MAJOR * 10000 + VER_MINOR * 100 + VER_PATCH;
		QVERIFY2(lines.contains(QString("host.version=%1\n").arg(version)), qPrintable(lines));
		QVERIFY2(lines.contains("host.where=setup\n"), qPrintable(lines));
	}

	void oldStylePluginsStillWork()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QCOMPARE(QString::fromStdString(manager.getPluginInfo(pluginPath())->strPluginName), QString("Test plugin"));
	}

	// --- Module counts ------------------------------------------------------

	void pluginWithoutModulesGivesOnlyItself()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(0, 0);
		QCOMPARE((int)modules.size(), 1);
		QVERIFY(modules[0].bExecute);
		QCOMPARE(QByteArray(modules[0].szModuleFileName), QByteArray::fromStdString(pluginPath()));
	}

	void modulesAreReturnedWithTheComponentID()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(3, 3);
		QCOMPARE((int)modules.size(), 4);
		QCOMPARE(modules[0].dwComponentID, modules[3].dwComponentID);
		QCOMPARE(QByteArray(modules[3].szModuleFileName), QByteArray("module3.dat"));
	}

	void theMaximumNumberOfModulesWorks()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(MAX_AUXILIARY_MODULES, MAX_AUXILIARY_MODULES);
		QCOMPARE((int)modules.size(), MAX_AUXILIARY_MODULES + 1);
	}

	// Would otherwise leave an entry with no file name, for a file that doesn't exist
	void pluginReturningFewerModulesGivesOnlyThose()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(5, 2);
		QCOMPARE((int)modules.size(), 3);
		QCOMPARE(QByteArray(modules[2].szModuleFileName), QByteArray("module2.dat"));
	}

	// The plugin writes past what it promised, which used to run off the end of the buffer
	void pluginReturningMoreModulesIsTreatedAsFailing()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(2, 20);
		QVERIFY(modules.empty());
	}

	void pluginReportingTooManyModulesIsTreatedAsFailing()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(MAX_AUXILIARY_MODULES + 1, MAX_AUXILIARY_MODULES + 1);
		QVERIFY(modules.empty());

		const std::vector<MPQDRAFTPLUGINMODULE> huge = modulesWithCounts(100000, 100000);
		QVERIFY(huge.empty());
	}

	// The limit is on the plugins' modules besides their DLLs, as MPQDraftPlugin.h says.
	// The old-style plugin's are only counted as the patch is prepared, once it's ready.
	void selectionWithTooManyModulesIsInvalid()
	{
		setModuleCounts(MAX_AUXILIARY_MODULES / 2 + 1, MAX_AUXILIARY_MODULES / 2 + 1);

		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		PluginManager::Preparation prepared;
		QTemporaryDir temp;
		QVERIFY(!manager.prepare({pluginPath(), newStylePluginPath()}, readinessFor({pluginPath(), newStylePluginPath()}),
			QDir::toNativeSeparators(temp.path()).toStdString(), prepared));
		QVERIFY2(prepared.error.code == CoreMessageCode::TooManyPluginFiles, prepared.error.text().c_str());
	}

	void aSelectionWithAsManyModulesAsAllowedIsValid()
	{
		setModuleCounts(MAX_AUXILIARY_MODULES / 2, MAX_AUXILIARY_MODULES / 2);

		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));
		const PluginManager::ValidationResult result = manager.validateSelection({pluginPath(), newStylePluginPath()});
		QVERIFY2(result.valid, result.errorMessage.text().c_str());
	}

	void moduleFileNamesAreAlwaysTerminated()
	{
		qputenv("MPQDRAFT_TEST_UNTERMINATED", "1");
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(1, 1);
		QCOMPARE((int)modules.size(), 2);
		QVERIFY(memchr(modules[1].szModuleFileName, '\0', sizeof(modules[1].szModuleFileName)) != NULL);
	}

	// What MPQDraft is set to is kept as given, for the patch request, as the plugins in the game are told the same
	void theLanguageChosenIsKeptAsGiven()
	{
		QCOMPARE(GetChosenPluginLanguage(), std::string());
		QVERIFY(SetPluginLanguage("zh-CN"));
		QCOMPARE(GetChosenPluginLanguage(), std::string("zh-CN"));
		QVERIFY(!SetPluginLanguage("not a language"));
		QCOMPARE(GetChosenPluginLanguage(), std::string("zh-CN"));
		QVERIFY(SetPluginLanguage(""));
		QCOMPARE(GetChosenPluginLanguage(), std::string());
	}

	// --- The whole selection at once ------------------------------------------

	// What MPQDraft's command line and the plugin page do with the plugins chosen, in one call:
	// ordered, checked, asked whether they're ready, and their modules with those of their settings
	void aSelectionIsPreparedInTheOrderTheyLoadWithTheirModules()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		const std::string related = pluginPath("TestPluginRelated.dll");
		for (const std::string& path : {related, newStylePluginPath(), pluginPath()})
			QVERIFY(manager.addPlugin(path, errorMessage));

		QTemporaryDir temp;
		PluginManager::Preparation prepared;
		QVERIFY2(manager.prepare({related, pluginPath(), newStylePluginPath()}, PluginManager::ReadinessInput(),
			QDir::toNativeSeparators(temp.path()).toStdString(), prepared), prepared.error.text().c_str());
		QCOMPARE(prepared.ordered, std::vector<std::string>({pluginPath(), newStylePluginPath(), related}));
		QVERIFY(prepared.incompatible.empty());

		// Each plugin's DLL, in that order, and the new-style ones' settings after their own
		std::vector<std::string> executed;
		for (const MPQDRAFTPLUGINMODULE& module : prepared.modules)
		{
			if (module.bExecute)
				executed.push_back(module.szModuleFileName);
		}
		QCOMPARE(executed, prepared.ordered);
		QVERIFY(prepared.modules.size() > executed.size());
	}

	void aSelectionThatCanNotBeUsedTogetherIsNotPrepared()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		const std::string related = pluginPath("TestPluginRelated.dll");
		QVERIFY(manager.addPlugin(related, errorMessage));

		QTemporaryDir temp;
		PluginManager::Preparation prepared;
		// It needs TestPlugin2
		QVERIFY(!manager.prepare({related}, PluginManager::ReadinessInput(), QDir::toNativeSeparators(temp.path()).toStdString(), prepared));
		QVERIFY(!prepared.error.empty());
		QVERIFY(prepared.modules.empty());
	}

	// A plugin for another game is named, with why
	void aPluginForAnotherGameIsNotPrepared()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		const std::string diablo = pluginPath("TestPluginDiablo.dll");
		QVERIFY(manager.addPlugin(diablo, errorMessage));
		PluginManager::ReadinessInput input;
		input.game = "starcraft";

		QTemporaryDir temp;
		PluginManager::Preparation prepared;
		QVERIFY(!manager.prepare({diablo}, input, QDir::toNativeSeparators(temp.path()).toStdString(), prepared));
		QCOMPARE((int)prepared.incompatible.size(), 1);
		QCOMPARE(prepared.incompatible[0].first, diablo);
		QVERIFY(!prepared.incompatible[0].second.otherGames.empty());
		QVERIFY(prepared.modules.empty());
	}

	// Every plugin's messages are kept, warnings as well as errors
	void aPluginThatIsNotReadyStopsThePreparation()
	{
		qputenv("MPQDRAFT_TEST_NOT_READY", "1");
		PluginManager manager;
		CoreMessage errorMessage;
		QVERIFY(manager.addPlugin(newStylePluginPath(), errorMessage));

		QTemporaryDir temp;
		PluginManager::Preparation prepared;
		QVERIFY(!manager.prepare({newStylePluginPath()}, PluginManager::ReadinessInput(), QDir::toNativeSeparators(temp.path()).toStdString(), prepared));
		QCOMPARE((int)prepared.messages.size(), 1);
		QVERIFY(prepared.messages[0].error);
		QVERIFY(prepared.error.empty());
		QVERIFY(prepared.modules.empty());
	}

	// The settings given are checked, and carried by their own module
	void theSettingsGivenArePrepared()
	{
		PluginManager manager;
		CoreMessage errorMessage;
		const std::string required = pluginPath("TestPluginRequired.dll");
		QVERIFY(manager.addPlugin(required, errorMessage));
		QTemporaryDir temp;
		const std::string folder = QDir::toNativeSeparators(temp.path()).toStdString();

		PluginManager::Preparation without;
		QVERIFY(!manager.prepare({required}, PluginManager::ReadinessInput(), folder, without));
		QVERIFY(!without.messages.empty());

		QFile mod(temp.filePath("mod.dat"));
		QVERIFY(mod.open(QIODevice::WriteOnly));
		mod.close();
		PluginManager::ReadinessInput input;
		input.settings[required] = {{"mod_file", QDir::toNativeSeparators(mod.fileName()).toStdString()}};
		PluginManager::Preparation with;
		QVERIFY2(manager.prepare({required}, input, folder, with), with.error.text().c_str());
		QVERIFY(with.modules.size() >= 2);
	}
};

QTEST_GUILESS_MAIN(PluginTests)
#include "tst_plugins.moc"
