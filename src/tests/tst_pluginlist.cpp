/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Tests of the plugin page's rows, without widgets

#include <QtTest>
#include "app/gui/helpers/pluginlist.h"

using State = PluginList::State;

class PluginListTests : public QObject
{
	Q_OBJECT

private:
	static PluginList::Row row(const QString& path, State state, bool wanted)
	{
		return PluginList::Row::of(path, state, wanted);
	}

private slots:
	void aPluginIsFoundByItsPathAsWindowsComparesThem()
	{
		PluginList list;
		list.list(row("C:\\Plugins\\One.qdp", State::Loaded, true));
		QCOMPARE(list.find("c:/plugins/ONE.qdp"), 0);
		QCOMPARE(list.find("C:\\Plugins\\Two.qdp"), -1);
	}

	void aNewPluginIsListedLast()
	{
		PluginList list;
		QCOMPARE(list.list(row("One.qdp", State::Loaded, true)), 0);
		QCOMPARE(list.list(row("Two.qdp", State::Failed, true)), 1);
		QCOMPARE(list.size(), 2);
		QCOMPARE(list.at(1).path, QString("Two.qdp"));
	}

	// Such as one that failed to load, and loads now
	void listingAPluginAgainKeepsItsPlace()
	{
		PluginList list;
		list.list(row("One.qdp", State::Failed, true));
		list.list(row("Two.qdp", State::Loaded, true));
		QCOMPARE(list.list(row("One.qdp", State::Loaded, true)), 0);
		QCOMPARE(list.size(), 2);
		QCOMPARE(list.at(0).state, State::Loaded);
	}

	void onlyALoadedPluginCanBeTicked()
	{
		PluginList list;
		for (State state : {State::Loaded, State::Incompatible, State::Failed, State::Missing, State::Crashed}) {
			list.list(row(QString("%1.qdp").arg((int)state), state, true));
		}
		QCOMPARE(list.tickedPaths(), QStringList({"0.qdp"}));
		QVERIFY(list.at(0).isTickable());
		for (int i = 1; i < list.size(); ++i) {
			QVERIFY(!list.at(i).isTickable());
			QVERIFY(!list.at(i).isTicked());
			QVERIFY(list.at(i).wanted);
		}
	}

	void theTickedPluginsAreGivenAsListed()
	{
		PluginList list;
		list.list(row("One.qdp", State::Loaded, true));
		list.list(row("Two.qdp", State::Loaded, false));
		list.list(row("Three.qdp", State::Loaded, true));
		QCOMPARE(list.tickedPaths(), QStringList({"One.qdp", "Three.qdp"}));
		list.setWanted(1, true);
		list.setWanted(0, false);
		QCOMPARE(list.tickedPaths(), QStringList({"Two.qdp", "Three.qdp"}));
	}

	// So it's ticked again once the game is one it's for
	void aPluginThatCantBeUsedKeepsWhetherItsWanted()
	{
		PluginList list;
		list.list(row("One.qdp", State::Loaded, true));
		list.list(row("Two.qdp", State::Loaded, false));
		list.setCompatible(0, false, "only for Diablo");
		list.setCompatible(1, false, "only for Diablo");
		QCOMPARE(list.at(0).state, State::Incompatible);
		QCOMPARE(list.at(0).reason, QString("only for Diablo"));
		QVERIFY(list.tickedPaths().isEmpty());

		list.setCompatible(0, true);
		list.setCompatible(1, true);
		QCOMPARE(list.at(0).state, State::Loaded);
		QVERIFY(list.at(0).reason.isEmpty());
		QCOMPARE(list.tickedPaths(), QStringList({"One.qdp"}));
	}

	// The tick it had in the settings is kept, as it is for one that failed to load
	void whetherAPluginThatCantBeUsedIsWantedCanBeChanged()
	{
		PluginList list;
		list.list(row("One.qdp", State::Loaded, false));
		list.setCompatible(0, false, "only for Diablo");
		list.setWanted(0, true);
		QVERIFY(list.tickedPaths().isEmpty());
		list.setCompatible(0, true);
		QCOMPARE(list.tickedPaths(), QStringList({"One.qdp"}));
	}

	// Only a plugin that loaded is asked whether it can be used
	void aPluginThatDidntLoadIsNeitherCompatibleNorNot()
	{
		PluginList list;
		list.list(row("One.qdp", State::Failed, true));
		list.list(row("Two.qdp", State::Missing, true));
		list.list(row("Three.qdp", State::Crashed, true));
		for (int i = 0; i < list.size(); ++i) {
			const State before = list.at(i).state;
			list.setCompatible(i, false, "only for Diablo");
			QCOMPARE(list.at(i).state, before);
			list.setCompatible(i, true);
			QCOMPARE(list.at(i).state, before);
		}
	}

	// One that's listed failed or missing may have been put right meanwhile. One
	// that crashed MPQDraft is tried again only when the user adds it again.
	void whichPluginsAreLoaded_data()
	{
		QTest::addColumn<int>("state");
		QTest::addColumn<bool>("byUser");
		QTest::addColumn<bool>("loaded");
		QTest::newRow("not listed") << -1 << false << true;
		QTest::newRow("loaded") << (int)State::Loaded << true << false;
		QTest::newRow("incompatible") << (int)State::Incompatible << true << false;
		QTest::newRow("failed") << (int)State::Failed << false << true;
		QTest::newRow("missing") << (int)State::Missing << false << true;
		QTest::newRow("crashed") << (int)State::Crashed << false << false;
		QTest::newRow("crashed, added again") << (int)State::Crashed << true << true;
	}

	void whichPluginsAreLoaded()
	{
		QFETCH(int, state);
		QFETCH(bool, byUser);
		QFETCH(bool, loaded);
		PluginList list;
		if (state >= 0) {
			list.list(row("One.qdp", (State)state, true));
		}
		QCOMPARE(list.needsLoading("One.qdp", byUser), loaded);
	}

	void aPluginCanBeRemoved()
	{
		PluginList list;
		list.list(row("One.qdp", State::Loaded, true));
		list.list(row("Two.qdp", State::Loaded, true));
		list.remove(0);
		QCOMPARE(list.size(), 1);
		QCOMPARE(list.find("Two.qdp"), 0);
		QCOMPARE(list.find("One.qdp"), -1);
	}
};

QTEST_GUILESS_MAIN(PluginListTests)
#include "tst_pluginlist.moc"
