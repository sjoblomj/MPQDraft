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

	// Sections are for settings, which this version doesn't read yet
	void sectionsAreSkipped()
	{
		PluginDescription description;
		std::string error;
		QVERIFY(parse("id=a\nname=Example\n[setting mod_file]\nname=Mod file\ntype=file\n", description, error));
		QCOMPARE(QString::fromStdString(description.name), QString("Example"));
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
