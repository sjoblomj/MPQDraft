/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_description.cpp : Tests reading new-style plugins' descriptions from their
// text. Reading them from a plugin's DLL is tested in tst_plugins.cpp.

#include <QtTest>
#include <QFile>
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
	// The SDK's sample is what plugin authors start from, and its comment asks
	// for it to be saved as UTF-8, which it has letters beyond ASCII to show
	void theSDKSamplesDescriptionIsUTF8AndReads()
	{
		QFile file(":/sdk/sampleplugin.ini");
		QVERIFY(file.open(QIODevice::ReadOnly));
		const std::string text = file.readAll().toStdString();
		QVERIFY(IsValidUtf8(text));
		PluginDescription description;
		std::string error;
		QVERIFY2(parse(text, description, error), error.c_str());
		QCOMPARE(description.settings.size(), (size_t)3);
	}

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

	// A file the plugin writes, such as a log, which ThunderGraft and
	// MpqFileLister had to make a text setting
	void anOutputSettingIsRead()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\n[setting log]\ntype=output\nlabel=Log\ndefault=example.log\nextensions=log,txt\n", description, error), error.c_str());
		const PluginSetting &setting = description.settings.at(0);
		QCOMPARE(setting.type, PluginSetting::Output);
		QCOMPARE(QString::fromStdString(setting.defaultValue), QString("example.log"));
		QCOMPARE((int)setting.extensions.size(), 2);
	}

	// As plugins get it, which was easy to write by mistake
	void aYesNoDefaultCanBeGivenAsPluginsGetIt()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\n[setting fast]\ntype=bool\nlabel=Fast\ndefault=1\n", description, error), error.c_str());
		QCOMPARE(QString::fromStdString(description.settings.at(0).defaultValue), QString("1"));
		QVERIFY2(parse("id=a\nname=Example\n[setting fast]\ntype=bool\nlabel=Fast\ndefault=0\n", description, error), error.c_str());
		QCOMPARE(QString::fromStdString(description.settings.at(0).defaultValue), QString("0"));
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
		QVERIFY2(parse("id=a\nname=Example\n[setting s]\ntype=text\nlabel=S\ntooltip=T\n[other thing]\nwhatever=1\nno equals sign\n",
			description, error), error.c_str());
		QCOMPARE((int)description.settings.size(), 1);
	}

	// --- Translations ---------------------------------------------------------

	void aDescriptionWithoutTranslationsIsTheSameInEveryLanguage()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=a\nname=Example\ndescription=Does things\n", description, error));
		const PluginDescription swedish = LocalizePluginDescription(description, "sv");
		QCOMPARE(QString::fromStdString(swedish.name), QString("Example"));
		QCOMPARE(QString::fromStdString(swedish.description), QString("Does things"));
	}

	void theNameAndDescriptionCanBeTranslated()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\nname.sv=Exempel\ndescription=Does things\ndescription.sv=G\xC3\xB6r saker\nname.ko=\xEC\x98\x88\n",
			description, error), error.c_str());
		// As it's written, until a language is asked for
		QCOMPARE(QString::fromStdString(description.name), QString("Example"));

		const PluginDescription swedish = LocalizePluginDescription(description, "sv");
		QCOMPARE(QString::fromStdString(swedish.name), QString("Exempel"));
		QCOMPARE(QString::fromUtf8(swedish.description.c_str()), QString::fromUtf8("G\xC3\xB6r saker"));
		QCOMPARE(QString::fromStdString(swedish.id), QString("a"));

		// Each text on its own
		const PluginDescription korean = LocalizePluginDescription(description, "ko");
		QCOMPARE(QString::fromUtf8(korean.name.c_str()), QString::fromUtf8("\xEC\x98\x88"));
		QCOMPARE(QString::fromStdString(korean.description), QString("Does things"));

		QCOMPARE(QString::fromStdString(LocalizePluginDescription(description, "de").name), QString("Example"));
		QCOMPARE(QString::fromStdString(LocalizePluginDescription(description, "").name), QString("Example"));
	}

	// The translation may come before what it translates
	void translationsMayComeInAnyOrder()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("name.sv=Exempel\nid=a\nname=Example\n", description, error));
		QCOMPARE(QString::fromStdString(LocalizePluginDescription(description, "sv").name), QString("Exempel"));
	}

	void aLanguageWithACountryFallsBackToTheLanguage()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=a\nname=Example\nname.sv=Exempel\nname.zh=\xE4\xBE\x8B\nname.zh-TW=\xE7\xAF\x84\n", description, error));
		QCOMPARE(QString::fromStdString(LocalizePluginDescription(description, "sv-SE").name), QString("Exempel"));
		QCOMPARE(QString::fromUtf8(LocalizePluginDescription(description, "zh-TW").name.c_str()), QString::fromUtf8("\xE7\xAF\x84"));
		QCOMPARE(QString::fromUtf8(LocalizePluginDescription(description, "zh-CN").name.c_str()), QString::fromUtf8("\xE4\xBE\x8B"));
		QCOMPARE(QString::fromUtf8(LocalizePluginDescription(description, "zh").name.c_str()), QString::fromUtf8("\xE4\xBE\x8B"));
	}

	// A translation for one country isn't used for another, nor for the language without one
	void aTranslationForACountryIsOnlyForThatCountry()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=a\nname=Example\nname.pt-BR=Exemplo\n", description, error));
		QCOMPARE(QString::fromStdString(LocalizePluginDescription(description, "pt-BR").name), QString("Exemplo"));
		QCOMPARE(QString::fromStdString(LocalizePluginDescription(description, "pt-PT").name), QString("Example"));
		QCOMPARE(QString::fromStdString(LocalizePluginDescription(description, "pt").name), QString("Example"));
	}

	void languagesAreMatchedWhateverTheirCase()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=a\nname=Example\nname.ZH-cn=\xE4\xBE\x8B\n", description, error));
		QCOMPARE(QString::fromUtf8(LocalizePluginDescription(description, "zh-CN").name.c_str()), QString::fromUtf8("\xE4\xBE\x8B"));
	}

	void aSettingsTextsCanBeTranslated()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\n"
			"[setting quality]\ntype=choice\nlabel=Quality\nlabel.sv=Kvalitet\ndescription=How good\ndescription.sv=Hur bra\n"
			"choice.low.sv=L\xC3\xA5g\nchoice.low=Low\nchoice.high=High\ndefault=high\n"
			"[setting player]\ntype=text\nlabel=Player\n", description, error), error.c_str());
		QCOMPARE((int)description.settings.size(), 2);
		QCOMPARE((int)description.settings[0].choices.size(), 2);
		QCOMPARE(QString::fromStdString(description.settings[0].label), QString("Quality"));

		const PluginDescription swedish = LocalizePluginDescription(description, "sv");
		QCOMPARE(QString::fromStdString(swedish.settings[0].label), QString("Kvalitet"));
		QCOMPARE(QString::fromStdString(swedish.settings[0].description), QString("Hur bra"));
		// What the plugin is given stays the same
		QCOMPARE(QString::fromStdString(swedish.settings[0].name), QString("quality"));
		QCOMPARE(QString::fromStdString(swedish.settings[0].choices[0].value), QString("low"));
		QCOMPARE(QString::fromUtf8(swedish.settings[0].choices[0].label.c_str()), QString::fromUtf8("L\xC3\xA5g"));
		QCOMPARE(QString::fromStdString(swedish.settings[0].choices[1].label), QString("High"));
		QCOMPARE(QString::fromStdString(swedish.settings[0].defaultValue), QString("high"));
		QCOMPARE(QString::fromStdString(swedish.settings[1].label), QString("Player"));
	}

	// So that a later MPQDraft can add keys under a choice
	void keysUnderAChoiceThatArentALanguageAreSkipped()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nname=Example\n[setting s]\ntype=choice\nlabel=S\n"
			"choice.low=Low\nchoice.low.x_y=Z\nchoice.low.description=Lower\nchoice.low.sv=L\xC3\xA5g\n", description, error), error.c_str());
		QCOMPARE((int)description.settings[0].choices.size(), 1);
		QCOMPARE(QString::fromStdString(LocalizePluginDescription(description, "description").settings[0].choices[0].label), QString("Low"));
		QCOMPARE(QString::fromUtf8(LocalizePluginDescription(description, "sv").settings[0].choices[0].label.c_str()), QString::fromUtf8("L\xC3\xA5g"));
	}

	void aTranslationGivenTwiceIsRefused()
	{
		QVERIFY(errorFor("id=a\nname=Example\nname.sv=Ett\nname.sv=Tv\xC3\xA5\n").find("name.sv") != std::string::npos);
		QVERIFY(errorFor("id=a\nname=Example\nname.sv=Ett\nname.SV=Tv\xC3\xA5\n").find("more than once") != std::string::npos);
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=text\nlabel=S\nlabel.sv=Ett\nlabel.sv=Tv\xC3\xA5\n"));
		QVERIFY(!parses("id=a\nname=Example\n[setting s]\ntype=choice\nlabel=S\nchoice.a=A\nchoice.a.sv=Ett\nchoice.a.sv=Tv\xC3\xA5\n"));
	}

	void aTranslatedNameCantBeTooLong()
	{
		QVERIFY(parses("id=a\nname=Example\nname.sv=" + std::string(255, 'x') + "\n"));
		QVERIFY(errorFor("id=a\nname=Example\nname.sv=" + std::string(256, 'x') + "\n").find("name.sv") != std::string::npos);
	}

	// As if it weren't there
	void anEmptyTranslationIsNotUsed()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=a\nname=Example\nname.sv=\n[setting s]\ntype=text\nlabel=S\nlabel.sv=\n", description, error));
		const PluginDescription swedish = LocalizePluginDescription(description, "sv");
		QCOMPARE(QString::fromStdString(swedish.name), QString("Example"));
		QCOMPARE(QString::fromStdString(swedish.settings[0].label), QString("S"));
	}

	void aTranslationOfAChoiceTheSettingHasNotGotIsRefused()
	{
		const std::string error = errorFor("id=a\nname=Example\n[setting s]\ntype=choice\nlabel=S\nchoice.a=A\nchoice.b.sv=B\n");
		QVERIFY2(error.find("'b'") != std::string::npos, error.c_str());
	}

	// Only these texts are translated. What isn't a language is left for later versions, as other unknown fields are.
	void otherFieldsWithADotAreIgnored()
	{
		PluginDescription description;
		std::string error;
		QVERIFY2(parse("id=a\nid.sv=b\nname=Example\nname.=Empty\nname.not a language=X\nname.abcdefghijklmnop=Long\nversion.sv=2\ngames.sv=x\n"
			"[setting s]\ntype=text\nlabel=S\ntype.sv=file\nlabel.-sv=T\n", description, error), error.c_str());
		const PluginDescription swedish = LocalizePluginDescription(description, "sv");
		QCOMPARE(QString::fromStdString(swedish.id), QString("a"));
		QCOMPARE(QString::fromStdString(swedish.name), QString("Example"));
		QCOMPARE(swedish.settings[0].type, PluginSetting::Text);
		QCOMPARE(QString::fromStdString(swedish.settings[0].label), QString("S"));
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

	// That's what the date is for: a later MPQDraft's descriptions can have what this one
	// doesn't know, and refuses for other reasons
	void aNewerMPQDraftIsWhatIsSaidToBeNeeded()
	{
		const QString error = QString::fromStdString(errorFor("id=a\nname=Example\nmpqdraft=20270601\n"
			"[setting s]\ntype=colour\nlabel=S\n"));
		QVERIFY2(error.contains("2027-06-01"), qPrintable(error));
		// Even without an id, or with the date after other mistakes
		const QString later = QString::fromStdString(errorFor("name=Example\nname=Again\nmpqdraft=20270601\n"));
		QVERIFY2(later.contains("2027-06-01"), qPrintable(later));
	}

	void theMPQDraftVersionIsADate()
	{
		QVERIFY(!parses("id=a\nname=Example\nmpqdraft=2026\n"));
		QVERIFY(!parses("id=a\nname=Example\nmpqdraft=2026-11-01\n"));
		QVERIFY(!parses("id=a\nname=Example\nmpqdraft=20261301\n"));
	}

	// --- What plugins say of each other ---------------------------------------

	void thePluginsAPluginNamesAreRead()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=a\nname=Example\nafter=com.one, com.two\nneeds=com.three\nconflicts= com.four ,com.five\n", description, error));
		QCOMPARE(description.after, std::vector<std::string>({"com.one", "com.two"}));
		QCOMPARE(description.needs, std::vector<std::string>({"com.three"}));
		QCOMPARE(description.conflicts, std::vector<std::string>({"com.four", "com.five"}));

		QVERIFY(parse("id=a\nname=Example\n", description, error));
		QVERIFY(description.after.empty() && description.needs.empty() && description.conflicts.empty());
	}

	void pluginsAreNamedByValidIDs()
	{
		for (const char *key : {"after", "needs", "conflicts"})
		{
			const std::string start = std::string("id=a\nname=Example\n") + key + "=";
			QVERIFY(parses(start + "com.other\n"));
			QVERIFY(!parses(start + "\n"));
			QVERIFY(!parses(start + "com.other,,com.third\n"));
			QVERIFY(!parses(start + "Com.Other\n"));
			QVERIFY(!parses(start + "two words\n"));
			QVERIFY(QString::fromStdString(errorFor(start + "Com.Other\n")).contains(key));
			QVERIFY(!parses(start + "com.other\n" + key + "=com.third\n"));
		}
	}

	// It would need itself, come after itself, or never be usable
	void aPluginCantNameItself()
	{
		QVERIFY(!parses("id=com.me\nname=Example\nafter=com.me\n"));
		QVERIFY(!parses("id=com.me\nname=Example\nneeds=com.other,com.me\n"));
		QVERIFY(!parses("id=com.me\nname=Example\nconflicts=com.me\n"));
		QVERIFY(parses("after=com.me\nid=com.you\nname=Example\n"));
		QVERIFY(!parses("after=com.me\nid=com.me\nname=Example\n"));
	}

	static PluginDescription plugin(const std::string &id, const std::string &relations = "")
	{
		PluginDescription description;
		std::string error;
		if (!ParsePluginDescription("id=" + id + "\nname=Plugin " + id + "\n" + relations, THIS_VERSION, description, error))
			qFatal("Bad test description: %s", error.c_str());
		return description;
	}

	// The IDs in load order, "(old)" for an old-style plugin, or the error
	static QString ordered(const std::vector<PluginDescription> &plugins, const std::vector<size_t> &oldStyleAt = {},
		const std::map<std::string, std::string> &knownNames = {})
	{
		std::vector<const PluginDescription *> pointers;
		for (const PluginDescription &description : plugins)
			pointers.push_back(&description);
		for (size_t place : oldStyleAt)
			pointers.insert(pointers.begin() + place, NULL);

		std::vector<size_t> order;
		CoreMessage error;
		if (!OrderPlugins(pointers, order, error, knownNames))
			return "error: " + QString::fromStdString(error.text());
		if (!error.empty())
			return "ordered, yet with the error: " + QString::fromStdString(error.text());

		QStringList ids;
		for (size_t place : order)
			ids << (place >= pointers.size() ? "(out of range)" : pointers[place] ? QString::fromStdString(pointers[place]->id) : "(old)");
		return ids.join(" ");
	}

	void pluginsThatSayNothingKeepTheirOrder()
	{
		QCOMPARE(ordered({}), QString(""));
		QCOMPARE(ordered({plugin("c"), plugin("a"), plugin("b")}), QString("c a b"));
		QCOMPARE(ordered({plugin("c"), plugin("a")}, {0, 2}), QString("(old) c (old) a"));
	}

	void aPluginIsLoadedAfterThoseItSaysItComesAfter()
	{
		QCOMPARE(ordered({plugin("a", "after=b\n"), plugin("b")}), QString("b a"));
		QCOMPARE(ordered({plugin("b"), plugin("a", "after=b\n")}), QString("b a"));
		QCOMPARE(ordered({plugin("a", "after=c,b\n"), plugin("b"), plugin("c")}), QString("b c a"));
	}

	// Only what has to move does
	void theOthersKeepTheirPlaces()
	{
		QCOMPARE(ordered({plugin("a", "after=d\n"), plugin("b"), plugin("c"), plugin("d")}), QString("b c d a"));
		QCOMPARE(ordered({plugin("a", "after=b\n"), plugin("b")}, {1}), QString("(old) b a"));
		QCOMPARE(ordered({plugin("a"), plugin("b", "after=c\n"), plugin("c"), plugin("d")}), QString("a c b d"));
	}

	void chainsAreFollowed()
	{
		QCOMPARE(ordered({plugin("a", "after=b\n"), plugin("b", "after=c\n"), plugin("c")}), QString("c b a"));
		QCOMPARE(ordered({plugin("a", "needs=b\n"), plugin("c"), plugin("b", "after=c\n")}), QString("c b a"));
	}

	// Coming after a plugin doesn't ask for it
	void comingAfterAPluginThatIsNotSelectedMeansNothing()
	{
		QCOMPARE(ordered({plugin("a", "after=missing\n"), plugin("b")}), QString("a b"));
	}

	void aPluginIsLoadedAfterThoseItNeeds()
	{
		QCOMPARE(ordered({plugin("a", "needs=b\n"), plugin("b")}), QString("b a"));
	}

	void aPluginThatNeedsOneThatIsNotSelectedIsRefused()
	{
		QString result = ordered({plugin("a", "needs=com.missing\n"), plugin("b")});
		QVERIFY2(result.startsWith("error: "), qPrintable(result));
		QVERIFY2(result.contains("Plugin a") && result.contains("com.missing"), qPrintable(result));

		// By its name, if it's one the user has in the list
		result = ordered({plugin("a", "needs=com.missing\n")}, {}, {{"com.missing", "The Missing Plugin"}});
		QVERIFY2(result.startsWith("error: ") && result.contains("The Missing Plugin") && !result.contains("com.missing"), qPrintable(result));
	}

	// Whichever of the two says so
	void pluginsThatConflictAreRefused()
	{
		QString result = ordered({plugin("a", "conflicts=b\n"), plugin("b")});
		QVERIFY2(result.startsWith("error: ") && result.contains("Plugin a") && result.contains("Plugin b"), qPrintable(result));
		result = ordered({plugin("b"), plugin("c"), plugin("a", "conflicts=b\n")});
		QVERIFY2(result.startsWith("error: ") && result.contains("Plugin a") && result.contains("Plugin b"), qPrintable(result));
		QVERIFY2(!result.contains("Plugin c"), qPrintable(result));

		QCOMPARE(ordered({plugin("a", "conflicts=missing\n"), plugin("b")}), QString("a b"));
	}

	void pluginsThatComeAfterEachOtherAreRefused()
	{
		QString result = ordered({plugin("a", "after=b\n"), plugin("b", "after=a\n"), plugin("c")});
		QVERIFY2(result.startsWith("error: ") && result.contains("Plugin a") && result.contains("Plugin b"), qPrintable(result));
		QVERIFY2(!result.contains("Plugin c"), qPrintable(result));

		// One that only waits for them isn't part of the problem
		result = ordered({plugin("d", "after=a\n"), plugin("a", "after=b\n"), plugin("b", "needs=c\n"), plugin("c", "after=a\n")});
		QVERIFY2(result.startsWith("error: ") && result.contains("Plugin a") && result.contains("Plugin b") && result.contains("Plugin c"), qPrintable(result));
		QVERIFY2(!result.contains("Plugin d"), qPrintable(result));
	}
};

QTEST_GUILESS_MAIN(DescriptionTests)
#include "tst_description.moc"
