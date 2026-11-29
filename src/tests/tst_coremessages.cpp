/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_coremessages.cpp : Tests the messages of MPQDraft's core, which the
// command line shows in English and the GUI in the user's language.

#include <QtTest>
#include <QTranslator>
#include "core/CoreMessage.h"
#include "app/gui/helpers/coremessagetext.h"
#include "translationlanguages.h"

class CoreMessageTests : public QObject
{
	Q_OBJECT

private slots:
	// The GUI has its own copy of each text, for the translations, which has
	// to say what the English one does
	void theGUIsEnglishIsTheCommandLinesForEveryMessage()
	{
		for (int i = (int)CoreMessageCode::None + 1; i < (int)CoreMessageCode::Count; i++)
		{
			const CoreMessage message((CoreMessageCode)i, {"first", "second", "third", "fourth"});
			QVERIFY2(!QString(coreMessageEnglish(message.code)).isEmpty(), qPrintable(QString::number(i)));
			QVERIFY2(!coreMessageTemplate(message.code).isEmpty(), qPrintable(QString::number(i)));
			QCOMPARE(coreMessageText(message), QString::fromStdString(message.text()));
		}
	}

	void theValuesArePutIn()
	{
		const CoreMessage message(CoreMessageCode::SamePluginTwice, {"One", "Two"});
		QCOMPARE(message.text(), std::string("The plugins 'One' and 'Two' can't be used together, as they're the same plugin. Choose only one of them."));
		QCOMPARE(coreMessageText(message), QString::fromStdString(message.text()));
	}

	// Such as a path with a % in it
	void aValueIsntTakenForAPlace()
	{
		const CoreMessage message(CoreMessageCode::CantOpenFile, {"C:\\100%1\\mod.exe"});
		QCOMPARE(message.text(), std::string("Unable to open file: C:\\100%1\\mod.exe"));
		QCOMPARE(coreMessageText(message), QString("Unable to open file: C:\\100%1\\mod.exe"));
	}

	void theValuesAreUtf8()
	{
		const CoreMessage message(CoreMessageCode::MPQMissing, {"C:\\\xC3\x85sa\\mod.mpq"});
		QCOMPARE(coreMessageText(message), QString::fromUtf8("The MPQ file does not exist: C:\\\xC3\x85sa\\mod.mpq"));
	}

	void detailsFollowTheMessage()
	{
		const CoreMessage message(CoreMessageCode::PluginNotLoaded, {"Plugin"},
			{CoreMessage(CoreMessageCode::PluginNotLoadedReason), CoreMessage::plain("Windows says no.")});
		QCOMPARE(message.text(), std::string("The plugin 'Plugin' could not be loaded. The file may not be a valid MPQDraft plugin, "
			"or it may be missing required dependencies. Windows says no."));
		QCOMPARE(coreMessageText(message), QString::fromStdString(message.text()));
	}

	void aPlainTextIsShownAsItIs()
	{
		QCOMPARE(CoreMessage::plain("50% done").text(), std::string("50% done"));
		QCOMPARE(coreMessageText(CoreMessage::plain("50% done")), QString("50% done"));
	}

	// In each language MPQDraft has, from the translations built into the
	// test as they are into MPQDraft, so the test needs no files beside it
	void everyMessageIsTranslated_data()
	{
		QTest::addColumn<QString>("language");
		const QStringList languages = embeddedLanguages();
		QVERIFY(!languages.isEmpty());
		for (const QString &language : languages)
			QTest::newRow(qPrintable(language)) << language;
	}

	void everyMessageIsTranslated()
	{
		QFETCH(QString, language);
		QTranslator translator;
		QVERIFY(translator.load(":/translations/mpqdraft_" + language + ".qm"));
		QCoreApplication::installTranslator(&translator);
		QStringList untranslated;
		for (int i = (int)CoreMessageCode::Text + 1; i < (int)CoreMessageCode::Count; i++)
		{
			const CoreMessageCode code = (CoreMessageCode)i;
			if (coreMessageTemplate(code) == QString::fromUtf8(coreMessageEnglish(code)))
				untranslated << coreMessageEnglish(code);
		}
		QCoreApplication::removeTranslator(&translator);
		QVERIFY2(untranslated.isEmpty(), qPrintable(untranslated.join("\n")));
	}

	void noMessageIsEmpty()
	{
		QVERIFY(CoreMessage().empty());
		QCOMPARE(CoreMessage().text(), std::string());
		QVERIFY(coreMessageText(CoreMessage()).isEmpty());
	}
};

QTEST_GUILESS_MAIN(CoreMessageTests)
#include "tst_coremessages.moc"
