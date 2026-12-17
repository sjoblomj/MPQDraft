/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_pluginselection.cpp : Tests the plugins listed and ticked for a patch or
// a SEMPQ, without the page that shows them. The plugins are made by the test,
// and only have a description, so they can be listed but not used.

#include <QtTest>
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>
#include "app/gui/helpers/pluginselection.h"
#include "core/PluginDescription.h"
#include "testpe.h"

typedef PluginList::State State;

class PluginSelectionTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;

	QString pathTo(const QString& name) const
	{
		return QDir::toNativeSeparators(tempDir->filePath(name));
	}

	QString createFile(const QString& name, const QByteArray& contents) const
	{
		QFile file(pathTo(name));
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test file");
		file.write(contents);
		return pathTo(name);
	}

	QString createPlugin(const QString& name, const QByteArray& extra = QByteArray()) const
	{
		const QByteArray description = "id=test." + name.section('.', 0, 0).toLatin1() + "\nname=Plugin " + name.section('.', 0, 0).toLatin1() + "\n" + extra;
		return createFile(name, makeTestPE({{10, PLUGIN_DESCRIPTION_RESOURCE, description}}));
	}

	static AppSettings::PluginEntry entry(const QString& path, bool checked, const PluginManager::SettingValues& settings = {})
	{
		AppSettings::PluginEntry entry;
		entry.path = path;
		entry.checked = checked;
		entry.settings = settings;
		return entry;
	}

	static std::function<PluginManager::ReadinessInput()> playing(const std::string& game)
	{
		return [game]() { PluginManager::ReadinessInput input; input.game = game; return input; };
	}

private slots:
	void initTestCase()
	{
		QCoreApplication::setOrganizationName("MPQDraftTests");
		QCoreApplication::setApplicationName("PluginSelectionTests");
	}

	void init()
	{
		QSettings().clear();
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
	}

	void cleanupTestCase()
	{
		QSettings().clear();
	}

	void anAddedPluginIsTicked()
	{
		PluginSelection selection;
		QString error;
		const QString path = createPlugin("one.qdp", "version=1.2\nauthor=Somebody\n");
		QVERIFY2(selection.add(path, error), qPrintable(error));
		QCOMPARE(selection.list().size(), 1);
		QCOMPARE(selection.list().at(0).heading, QString("Plugin one 1.2 (one.qdp)"));
		QCOMPARE(selection.list().at(0).details, QString("By Somebody"));
		QCOMPARE(selection.tickedPaths(), std::vector<std::string>({path.toStdString()}));

		// Adding it again ticks it
		selection.setWanted(0, false);
		QVERIFY(selection.tickedPaths().empty());
		QVERIFY(selection.add(path, error));
		QCOMPARE(selection.list().size(), 1);
		QCOMPARE(selection.tickedPaths().size(), size_t(1));
	}

	void aPluginThatCannotBeLoadedIsListedWithWhyItFailed()
	{
		PluginSelection selection;
		QString error;
		QVERIFY(!selection.add(createFile("broken.qdp", "not a plugin"), error));
		QVERIFY(!error.isEmpty());
		QCOMPARE(selection.list().at(0).state, State::Failed);
		QVERIFY(selection.tickedPaths().empty());

		// It's tried again, as it may have been put right
		createPlugin("broken.qdp");
		QVERIFY2(selection.add(pathTo("broken.qdp"), error), qPrintable(error));
		QCOMPARE(selection.list().size(), 1);
		QCOMPARE(selection.list().at(0).state, State::Loaded);
	}

	// What's remembered is listed as it was, and given back as it was, whatever became of it
	void whatIsRestoredIsKept()
	{
		const QList<AppSettings::PluginEntry> entries = {
			entry(createPlugin("ticked.qdp", "[setting player]\ntype=text\nlabel=Player\n"), true, {{"player", "Raynor"}}),
			entry(pathTo("missing.qdp"), true),
			entry(createFile("broken.qdp", "not a plugin"), true),
			entry(createPlugin("unticked.qdp"), false)};
		PluginSelection selection;
		selection.restore(entries);

		const State states[] = {State::Loaded, State::Missing, State::Failed, State::Loaded};
		const QList<AppSettings::PluginEntry> kept = selection.entries();
		QCOMPARE(kept.size(), entries.size());
		for (int i = 0; i < entries.size(); i++)
		{
			QCOMPARE(selection.list().at(i).state, states[i]);
			QCOMPARE(kept[i].path, entries[i].path);
			QCOMPARE(kept[i].checked, entries[i].checked);
			QCOMPARE(kept[i].settings, entries[i].settings);
		}

		const QList<AppSettings::PluginEntry> ticked = selection.tickedEntries();
		QCOMPARE(ticked.size(), 1);
		QCOMPARE(ticked[0].path, entries[0].path);
		QCOMPARE(ticked[0].settings, entries[0].settings);
	}

	void aPluginThatCrashedIsOnlyLoadedWhenItsAddedAgain()
	{
		const QString path = createPlugin("crasher.qdp");
		AppSettings::setLoadingPlugin(path);
		QVERIFY(PluginSelection::hasCrashed(path));

		PluginSelection selection;
		selection.restore({entry(path, true)});
		QCOMPARE(selection.list().at(0).state, State::Crashed);
		QVERIFY(selection.tickedPaths().empty());

		QString error;
		QVERIFY2(selection.add(path, error), qPrintable(error));
		QCOMPARE(selection.list().at(0).state, State::Loaded);
		QVERIFY(!PluginSelection::hasCrashed(path));
		QVERIFY(AppSettings::loadingPlugin().isEmpty());
	}

	void aRemovedPluginIsForgotten()
	{
		const QString path = createPlugin("crasher.qdp");
		AppSettings::setCrashedPlugins({path});
		PluginSelection selection;
		selection.restore({entry(path, true)});
		selection.remove(0);
		QCOMPARE(selection.list().size(), 0);
		QVERIFY(!PluginSelection::hasCrashed(path));
	}

	void aPluginForAnotherGameCantBeUsedUntilTheGameIsChosen()
	{
		PluginSelection selection;
		selection.restore({entry(createPlugin("diablo.qdp", "games=diablo2\n"), true)});
		selection.setReadinessInput(playing("starcraft"));
		selection.updateCompatibility();
		QCOMPARE(selection.list().at(0).state, State::Incompatible);
		QVERIFY(selection.list().at(0).reason.contains("Diablo II"));
		QVERIFY(selection.tickedPaths().empty());
		QVERIFY(selection.entries()[0].checked);

		selection.setReadinessInput(playing("d2"));
		selection.updateCompatibility();
		QCOMPARE(selection.tickedPaths().size(), size_t(1));
	}

	void nothingTickedIsReady()
	{
		PluginSelection selection;
		const PluginSelection::Outcome outcome = selection.prepare();
		QCOMPARE(outcome.state, PluginSelection::Outcome::Ready);
		std::vector<MPQDRAFTPLUGINMODULE> modules(1);
		QString error;
		QVERIFY(selection.modules(modules, error));
		QVERIFY(modules.empty());
	}

	void aPluginForAnotherGameIsRefused()
	{
		PluginSelection selection;
		selection.restore({entry(createPlugin("diablo.qdp", "games=diablo2\n"), true)});
		selection.setReadinessInput(playing("starcraft"));
		const PluginSelection::Outcome outcome = selection.prepare();
		QCOMPARE(outcome.state, PluginSelection::Outcome::Refused);
		QCOMPARE(outcome.refused.size(), 1);
		QCOMPARE(outcome.refused[0].first, QString("Plugin diablo"));
	}

	// These plugins have no code to run
	void aPluginWhoseCodeCannotBeLoadedFails()
	{
		PluginSelection selection;
		selection.restore({entry(createPlugin("empty.qdp"), true)});
		const PluginSelection::Outcome outcome = selection.prepare();
		QCOMPARE(outcome.state, PluginSelection::Outcome::Failed);
		QVERIFY2(outcome.error.contains("Plugin empty"), qPrintable(outcome.error));

		std::vector<MPQDRAFTPLUGINMODULE> modules;
		QString error;
		QVERIFY(!selection.modules(modules, error));
		QCOMPARE(error, outcome.error);
	}

	void twoCopiesOfAPluginCantBeUsedTogether()
	{
		PluginSelection selection;
		const QString path = createPlugin("copy.qdp");
		QVERIFY(QFile::copy(path, pathTo("copy2.qdp")));
		selection.restore({entry(path, true), entry(pathTo("copy2.qdp"), true)});
		QCOMPARE(selection.problem().code, CoreMessageCode::SamePluginTwice);
		selection.setWanted(1, false);
		QVERIFY(selection.problem().empty());
	}

	void settingsThePluginCantUseAreSaidToBe()
	{
		PluginSelection selection;
		const QString path = createPlugin("set.qdp", "[setting player]\ntype=text\nlabel=Player\nrequired=yes\n");
		selection.restore({entry(path, true)});
		QVERIFY2(selection.settingsProblem(path, {{"player", ""}}).contains("Player"), qPrintable(selection.settingsProblem(path, {{"player", ""}})));
		QCOMPARE(selection.settingsProblem(path, {{"player", "Raynor"}}), QString());

		selection.setSettingValues(path, {{"player", "Raynor"}});
		QCOMPARE(selection.settingValues(path).at("player"), std::string("Raynor"));
	}

	// A setting that's greyed is as if the user hadn't given it, however it was left
	void aDisabledSettingIsNeitherCheckedNorUsed()
	{
		const QByteArray settings =
			"[setting log]\ntype=bool\nlabel=Log\n"
			"[setting player]\ntype=text\nlabel=Player\nrequired=yes\nenabled_if=log:yes\n"
			"[setting colour]\ntype=text\nlabel=Colour\ndefault=red\nenabled_if=log:yes\n"
			"[setting mod_file]\ntype=file\nlabel=Mod file\nenabled_if=log:yes\n"
			"[setting log_file]\ntype=output\nlabel=Log file\ndefault=logs/a.log\nenabled_if=log:yes\n";
		const QString path = createPlugin("set.qdp", settings);
		PluginManager::SettingValues given = {{"log", "no"}, {"colour", "blue"}, {"mod_file", "missing.mpq"}, {"log_file", "b.log"}};

		PluginManager manager;
		CoreMessage error;
		QVERIFY2(manager.addPlugin(path.toStdString(), error), error.text().c_str());
		std::vector<std::pair<std::string, std::string>> values;
		std::vector<PluginManager::ReadinessMessage> messages;
		QVERIFY(manager.resolveSettings(path.toStdString(), given, values, messages));
		const std::vector<std::pair<std::string, std::string>> expected =
			{{"log", "0"}, {"player", ""}, {"colour", "red"}, {"mod_file", ""}, {"log_file", ""}};
		QCOMPARE(values, expected);

		// The player and the file are then missing
		given["log"] = "yes";
		QVERIFY(!manager.resolveSettings(path.toStdString(), given, values, messages));
		QCOMPARE((int)messages.size(), 2);
	}

	void aPluginsImageIsFoundByItsPath()
	{
		PluginSelection selection;
		std::string data;
		QVERIFY(!selection.image(createPlugin("without.qdp"), data));
		QVERIFY(selection.image(createFile("with.qdp", makeTestPE({{10, PLUGIN_IMAGE_RESOURCE, "png"}})), data));
		QCOMPARE(data, std::string("png"));
	}
};

QTEST_GUILESS_MAIN(PluginSelectionTests)
#include "tst_pluginselection.moc"
