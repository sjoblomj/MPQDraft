/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_translations.cpp : Checks that Qt's own translations, such as those of the
// wizard's buttons, are built into MPQDraft. Releases are a single exe, with no
// translations folder beside it.

#include <QtTest>
#include <QTranslator>
#include "app/gui/helpers/qttranslations.h"
#include "translationlanguages.h"

class TranslationTests : public QObject
{
	Q_OBJECT

private slots:
	void qtTranslationsAreEmbedded_data()
	{
		QTest::addColumn<QString>("code");

		const QStringList languages = embeddedLanguages();
		QVERIFY(!languages.isEmpty());
		for (const QString &language : languages)
			QTest::newRow(qPrintable(language)) << language;
	}

	void qtTranslationsAreEmbedded()
	{
		QFETCH(QString, code);

		QTranslator translator;
		QVERIFY(loadQtTranslator(translator, code, EMBEDDED_QT_TRANSLATIONS));
		QVERIFY(!translator.translate("QWizard", "&Next >").isEmpty());
	}
};

QTEST_GUILESS_MAIN(TranslationTests)
#include "tst_translations.moc"
