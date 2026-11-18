/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_description.cpp : Tests reading new-style plugins' descriptions from their
// text. Reading them from a plugin's DLL is tested in tst_plugins.cpp.

#include <QtTest>
#include <string>
#include "core/PluginDescription.h"

static const uint32_t THIS_VERSION = 20261117;

class DescriptionTests : public QObject
{
	Q_OBJECT

private:
	static bool parse(const std::string &text, PluginDescription &description, std::string &error)
	{
		return ParsePluginDescription(text, THIS_VERSION, description, error);
	}

	static bool parses(const std::string &text)
	{
		PluginDescription description;
		std::string error;
		return parse(text, description, error);
	}

	// Fails with a reason
	static std::string errorFor(const std::string &text)
	{
		PluginDescription description;
		std::string error;
		if (parse(text, description, error))
			return "(parsed)";
		return error.empty() ? "(no reason)" : error;
	}

private slots:
	void theSmallestDescriptionHasAnIDAndAName()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=com.example.plugin\nname=Example\n", description, error));
		QCOMPARE(QString::fromStdString(description.id), QString("com.example.plugin"));
		QCOMPARE(QString::fromStdString(description.name), QString("Example"));
		QVERIFY(description.version.empty());
		QVERIFY(description.games.empty());
		QCOMPARE(description.minMPQDraftVersion, (uint32_t)0);
	}

	void everyFieldIsRead()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse(
			"id=com.example.plugin\n"
			"name=Example\n"
			"version=1.2.0\n"
			"author=Someone\n"
			"description=Does things\n"
			"games=starcraft, broodwar\n"
			"mpqdraft=20261101\n", description, error));
		QCOMPARE(QString::fromStdString(description.version), QString("1.2.0"));
		QCOMPARE(QString::fromStdString(description.author), QString("Someone"));
		QCOMPARE(QString::fromStdString(description.description), QString("Does things"));
		QCOMPARE((int)description.games.size(), 2);
		QCOMPARE(QString::fromStdString(description.games[0]), QString("starcraft"));
		QCOMPARE(QString::fromStdString(description.games[1]), QString("broodwar"));
		QCOMPARE(description.minMPQDraftVersion, (uint32_t)20261101);
	}

	void spacesCommentsBlankLinesAndWindowsLineEndsAreAllowed()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("; A comment\r\n# Another\r\n\r\n  id = com.example.plugin  \r\n\tname\t=\tTwo words\t\r\n", description, error));
		QCOMPARE(QString::fromStdString(description.id), QString("com.example.plugin"));
		QCOMPARE(QString::fromStdString(description.name), QString("Two words"));
	}

	// Notepad starts UTF-8 files with a byte order mark
	void aByteOrderMarkIsSkipped()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("\xEF\xBB\xBFid=com.example.plugin\nname=Example", description, error));
		QCOMPARE(QString::fromStdString(description.id), QString("com.example.plugin"));
	}

	void namesAreUTF8()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=com.example.plugin\nname=Caf\xC3\xA9 \xD0\x96\n", description, error));
		QCOMPARE(QString::fromStdString(description.name), QString::fromUtf8("Caf\xC3\xA9 \xD0\x96"));
	}

	void textThatIsntUTF8IsRefused()
	{
		QVERIFY(!parses("id=com.example.plugin\nname=Caf\xE9\n"));
	}

	void theIDIsRequired()
	{
		QVERIFY(QString::fromStdString(errorFor("name=Example\n")).contains("id"));
	}

	void theNameIsRequired()
	{
		QVERIFY(QString::fromStdString(errorFor("id=com.example.plugin\n")).contains("name"));
		QVERIFY(!parses("id=com.example.plugin\nname=\n"));
	}

	void IDsAreLowerCaseLettersDigitsDotsDashesAndUnderscores()
	{
		QVERIFY(parses("id=com.example-1.my_plugin\nname=Example\n"));
		QVERIFY(!parses("id=Com.Example\nname=Example\n"));
		QVERIFY(!parses("id=com example\nname=Example\n"));
		QVERIFY(!parses("id=com/example\nname=Example\n"));
		QVERIFY(!parses("id=.example\nname=Example\n"));
		QVERIFY(!parses("id=" + std::string(PLUGIN_ID_MAX_LENGTH + 1, 'a') + "\nname=Example\n"));
		QVERIFY(parses("id=" + std::string(PLUGIN_ID_MAX_LENGTH, 'a') + "\nname=Example\n"));
	}

	void namesCantBeTooLong()
	{
		QVERIFY(parses("id=a\nname=" + std::string(PLUGIN_NAME_MAX_LENGTH, 'x') + "\n"));
		QVERIFY(!parses("id=a\nname=" + std::string(PLUGIN_NAME_MAX_LENGTH + 1, 'x') + "\n"));
	}

	void aFieldGivenTwiceIsRefused()
	{
		QVERIFY(QString::fromStdString(errorFor("id=a\nname=One\nname=Two\n")).contains("name"));
	}

	void aLineWithoutAnEqualsSignIsRefused()
	{
		QVERIFY(QString::fromStdString(errorFor("id=a\nname=Example\nversion 1.0\n")).contains("3"));
	}

	// So later versions of MPQDraft can add fields
	void unknownFieldsAreIgnored()
	{
		QVERIFY(parses("id=a\nname=Example\nwebsite=https://example.com\n"));
	}

	// --- Settings -----------------------------------------------------------

	void aDescriptionNeedNotHaveSettings()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=a\nname=Example\n", description, error));
		QVERIFY(description.settings.empty());
	}

	void aFileSettingIsRead()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\n"
			"[setting mod_file]\n"
			"type=file\n"
			"label=Mod file\n"
			"description=The mod to load\n"
			"required=yes\n"
			"extensions=mpq, scx\n", description, error), error.c_str());
		QCOMPARE((int)description.settings.size(), 1);
		const PluginSetting &setting = description.settings[0];
		QCOMPARE(QString::fromStdString(setting.name), QString("mod_file"));
		QCOMPARE(setting.type, PluginSetting::File);
		QCOMPARE(QString::fromStdString(setting.label), QString("Mod file"));
		QCOMPARE(QString::fromStdString(setting.description), QString("The mod to load"));
		QVERIFY(setting.required);
		QCOMPARE((int)setting.extensions.size(), 2);
		QCOMPARE(QString::fromStdString(setting.extensions[0]), QString("mpq"));
		QCOMPARE(QString::fromStdString(setting.extensions[1]), QString("scx"));
	}

	void aTextSettingIsRead()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\n[setting player]\ntype=text\nlabel=Player name\ndefault=Raynor\n", description, error), error.c_str());
		const PluginSetting &setting = description.settings.at(0);
		QCOMPARE(setting.type, PluginSetting::Text);
		QCOMPARE(QString::fromStdString(setting.defaultValue), QString("Raynor"));
		QVERIFY(!setting.required);
	}

	// Plugins are given "1" or "0"
	void aYesNoSettingIsRead()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\n"
			"[setting fast]\ntype=bool\nlabel=Fast\ndefault=yes\n"
			"[setting slow]\ntype=bool\nlabel=Slow\n", description, error), error.c_str());
		QCOMPARE(description.settings.at(0).type, PluginSetting::Bool);
		QCOMPARE(QString::fromStdString(description.settings.at(0).defaultValue), QString("1"));
		QCOMPARE(QString::fromStdString(description.settings.at(1).defaultValue), QString("0"));
	}

	void aChoiceSettingKeepsItsChoicesInOrder()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\n[setting quality]\ntype=choice\nlabel=Quality\n"
			"choice.low=Low\nchoice.high=High quality\nchoice.medium=Medium\ndefault=medium\n", description, error), error.c_str());
		const PluginSetting &setting = description.settings.at(0);
		QCOMPARE(setting.type, PluginSetting::Choice);
		QCOMPARE((int)setting.choices.size(), 3);
		QCOMPARE(QString::fromStdString(setting.choices[0].value), QString("low"));
		QCOMPARE(QString::fromStdString(setting.choices[1].value), QString("high"));
		QCOMPARE(QString::fromStdString(setting.choices[1].label), QString("High quality"));
		QCOMPARE(QString::fromStdString(setting.choices[2].value), QString("medium"));
		QCOMPARE(QString::fromStdString(setting.defaultValue), QString("medium"));
	}

	void settingsKeepTheirOrder()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\n[setting zeta]\ntype=text\nlabel=Z\n[setting alpha]\ntype=text\nlabel=A\n",
			description, error), error.c_str());
		QCOMPARE(QString::fromStdString(description.settings.at(0).name), QString("zeta"));
		QCOMPARE(QString::fromStdString(description.settings.at(1).name), QString("alpha"));
	}

	void aSettingNeedsATypeAndALabel()
	{
		QVERIFY(QString::fromStdString(errorFor("id=a\nname=Example\n[setting s]\nlabel=S\n")).contains("type"));
		QVERIFY(QString::fromStdString(errorFor("id=a\nname=Example\n[setting s]\ntype=text\n")).contains("label"));
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=text\nlabel=\n"));
	}

	// A plugin using a later type should say it needs a later MPQDraft
	void anUnknownTypeIsRefused()
	{
		QVERIFY(QString::fromStdString(errorFor("id=a\nname=Example\n[setting s]\ntype=colour\nlabel=S\n")).contains("colour"));
	}

	void settingNamesAreLowerCaseLettersDigitsAndUnderscores()
	{
		QVERIFY(parses("id=a\nname=Example\n[setting mod_file2]\ntype=text\nlabel=S\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting Mod]\ntype=text\nlabel=S\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting 2mod]\ntype=text\nlabel=S\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting mod-file]\ntype=text\nlabel=S\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting]\ntype=text\nlabel=S\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting " + std::string(PLUGIN_SETTING_NAME_MAX_LENGTH + 1, 'a') + "]\ntype=text\nlabel=S\n"));
		QVERIFY(parses("id=a\nname=Example\n[setting " + std::string(PLUGIN_SETTING_NAME_MAX_LENGTH, 'a') + "]\ntype=text\nlabel=S\n"));
	}

	void aSettingDeclaredTwiceIsRefused()
	{
		QVERIFY(QString::fromStdString(errorFor("id=a\nname=Example\n[setting s]\ntype=text\nlabel=S\n[setting s]\ntype=text\nlabel=T\n")).contains("s"));
	}

	void aFieldGivenTwiceInASettingIsRefused()
	{
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=text\nlabel=S\nlabel=T\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=choice\nlabel=S\nchoice.a=A\nchoice.a=B\n"));
	}

	void tooManySettingsAreRefused()
	{
		std::string text = "id=a\nname=Example\n";
		for (int i = 0; i < PLUGIN_MAX_SETTINGS; i++)
			text += "[setting s" + std::to_string(i) + "]\ntype=text\nlabel=S\n";
		QVERIFY(parses(text));
		QVERIFY(!parses(text + "[setting extra]\ntype=text\nlabel=S\n"));
	}

	void aChoiceNeedsChoicesAndADefaultAmongThem()
	{
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=choice\nlabel=S\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=choice\nlabel=S\nchoice.a=A\ndefault=b\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=choice\nlabel=S\nchoice.A=A\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=choice\nlabel=S\nchoice.a=\n"));
	}

	// A path written in the description would only work on the author's computer
	void aFileSettingCantHaveADefault()
	{
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=file\nlabel=S\ndefault=C:\\mod.mpq\n"));
	}

	void yesAndNoAreWrittenAsSuch()
	{
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=bool\nlabel=S\ndefault=true\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=text\nlabel=S\nrequired=1\n"));
		QVERIFY(parses("id=a\nname=Example\n[setting s]\ntype=text\nlabel=S\nrequired=no\n"));
	}

	// A yes/no setting always has a value
	void aYesNoSettingCantBeRequired()
	{
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=bool\nlabel=S\nrequired=yes\n"));
	}

	void fieldsForOtherTypesAreRefused()
	{
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=text\nlabel=S\nextensions=mpq\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=text\nlabel=S\nchoice.a=A\n"));
	}

	void extensionsAreLettersAndDigits()
	{
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=file\nlabel=S\nextensions=.mpq\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=file\nlabel=S\nextensions=mpq,,scx\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=file\nlabel=S\nextensions=*\n"));
	}

	void aLineWithoutAnEqualsSignInASettingIsRefused()
	{
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=text\nlabel S\n"));
	}

	// Later versions may add fields, and sections for other things
	void unknownFieldsAndSectionsAreIgnored()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\n[setting s]\ntype=text\nlabel=S\nlabel.sv=T\n[other thing]\nwhatever=1\nno equals sign\n",
			description, error), error.c_str());
		QCOMPARE((int)description.settings.size(), 1);
	}

	// Each section ends the fields before it
	void fieldsAfterASectionBelongToIt()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=a\nname=Example\n[setting s]\ntype=text\nlabel=S\nversion=2.0\n", description, error));
		QVERIFY(description.version.empty());
	}

	void anEmptyGameIsRefused()
	{
		QVERIFY(!parses("id=a\nname=Example\ngames=starcraft,,broodwar\n"));
		QVERIFY(!parses("id=a\nname=Example\ngames=\n"));
	}

	void pluginsNeedingANewerMPQDraftAreRefused()
	{
		QVERIFY(parses("id=a\nname=Example\nmpqdraft=20261117\n"));
		const QString error = QString::fromStdString(errorFor("id=a\nname=Example\nmpqdraft=20261118\n"));
		QVERIFY(error.contains("2026-11-18"));
	}

	void theMPQDraftVersionIsADate()
	{
		QVERIFY(!parses("id=a\nname=Example\nmpqdraft=2026\n"));
		QVERIFY(!parses("id=a\nname=Example\nmpqdraft=2026-11-01\n"));
		QVERIFY(!parses("id=a\nname=Example\nmpqdraft=20261301\n"));
	}
};

QTEST_GUILESS_MAIN(DescriptionTests)
#include "tst_description.moc"
