/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_settingsdialog.cpp : Tests the dialog that shows new-style plugins'
// settings, without showing it.

#include <QtTest>
#include <QDir>
#include <QApplication>
#include "app/gui/pluginsettingsdialog.h"

class SettingsDialogTests : public QObject
{
	Q_OBJECT

private:
	static std::vector<PluginSetting> settings()
	{
		PluginDescription description;
		CoreMessage error;
		if (!ParsePluginDescription("id=a\nname=A\n"
			"[setting mod_file]\ntype=file\nlabel=Mod file\nextensions=mpq\n"
			"[setting player]\ntype=text\nlabel=Player\ndefault=Raynor\n"
			"[setting fast]\ntype=bool\nlabel=Fast\n"
			"[setting quality]\ntype=choice\nlabel=Quality\nchoice.low=Low\nchoice.high=High\ndefault=high\n"
			"[setting colour]\ntype=choice\nlabel=Colour\nchoice.red=Red\n"
			"[setting log]\ntype=output\nlabel=Log\ndefault=a.log\n", 99999999, description, error))
			qFatal("%s", error.text().c_str());
		return description.settings;
	}

private slots:
	void itStartsWithTheDefaults()
	{
		PluginSettingsDialog dialog("A", settings(), {}, nullptr);
		const PluginManager::SettingValues values = dialog.values();
		QCOMPARE(QString::fromStdString(values.at("mod_file")), QString(""));
		QCOMPARE(QString::fromStdString(values.at("player")), QString("Raynor"));
		QCOMPARE(QString::fromStdString(values.at("fast")), QString("0"));
		QCOMPARE(QString::fromStdString(values.at("quality")), QString("high"));
		// A choice without a default can be left without one
		QCOMPARE(QString::fromStdString(values.at("colour")), QString(""));
	}

	void itStartsWithTheValuesGiven()
	{
		const std::string file = QDir::toNativeSeparators(QDir::current().absoluteFilePath("mod.mpq")).toStdString();
		PluginSettingsDialog dialog("A", settings(),
			{{"mod_file", file}, {"player", "Zeratul"}, {"fast", "1"}, {"quality", "low"}, {"colour", "red"}}, nullptr);
		const PluginManager::SettingValues values = dialog.values();
		QCOMPARE(values.at("mod_file"), file);
		QCOMPARE(QString::fromStdString(values.at("player")), QString("Zeratul"));
		QCOMPARE(QString::fromStdString(values.at("fast")), QString("1"));
		QCOMPARE(QString::fromStdString(values.at("quality")), QString("low"));
		QCOMPARE(QString::fromStdString(values.at("colour")), QString("red"));
	}

	void filesAreGivenFullPaths()
	{
		PluginSettingsDialog dialog("A", settings(), {{"mod_file", "mods/mod.mpq"}}, nullptr);
		QCOMPARE(QString::fromStdString(dialog.values().at("mod_file")),
			QDir::toNativeSeparators(QDir::current().absoluteFilePath("mods/mod.mpq")));
	}

	// A name without a folder is in the game's folder, which the dialog doesn't know
	void anOutputFileIsKeptAsGiven()
	{
		PluginSettingsDialog dialog("A", settings(), {}, nullptr);
		QCOMPARE(QString::fromStdString(dialog.values().at("log")), QString("a.log"));
		PluginSettingsDialog given("A", settings(), {{"log", " logs\\b.log "}}, nullptr);
		QCOMPARE(QString::fromStdString(given.values().at("log")), QString("logs\\b.log"));
	}

	void valuesAreShownAsTheUserKnowsThem()
	{
		const std::vector<PluginSetting> all = settings();
		QCOMPARE(PluginSettingsDialog::displayValue(all[2], "1"), QString("Yes"));
		QCOMPARE(PluginSettingsDialog::displayValue(all[2], "0"), QString("No"));
		QCOMPARE(PluginSettingsDialog::displayValue(all[3], "low"), QString("Low"));
		QCOMPARE(PluginSettingsDialog::displayValue(all[1], "Zeratul"), QString("Zeratul"));
		QCOMPARE(PluginSettingsDialog::displayValue(all[0], ""), QString("(None)"));
	}
};

QTEST_MAIN(SettingsDialogTests)
#include "tst_settingsdialog.moc"
