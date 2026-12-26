/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_translations.cpp : Checks that Qt's own translations, such as those of the
// wizard's buttons, are built into MPQDraft, as releases are a single exe, with
// no translations folder beside it. Also checks that no two things on a wizard's
// page have the same shortcut key, in any language. CheckTranslations.cmake
// checks that every text is translated.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <QtTest>
#include <QAbstractButton>
#include <QApplication>
#include <QLabel>
#include <QMap>
#include <QSettings>
#include <QTabWidget>
#include <QTranslator>
#include <QWizard>
#include "app/gui/patchwizard.h"
#include "app/gui/sempqwizard.h"
#include "app/gui/quicklaunchdialog.h"
#include "app/gui/rememberapplicationdialog.h"
#include "app/gui/helpers/qttranslations.h"
#include "translationlanguages.h"

// The texts in a widget that can have a shortcut key. The contents of tabs are
// left out, as only one tab is shown at a time. What's in a closed section, such
// as the advanced settings, counts.
static QStringList shortcutTexts(const QWidget* parent)
{
	QStringList texts;
	for (const QObject* child : parent->children())
	{
		const QWidget* widget = qobject_cast<const QWidget*>(child);
		if (!widget)
			continue;
		if (const QTabWidget* tabs = qobject_cast<const QTabWidget*>(widget))
		{
			for (int i = 0; i < tabs->count(); i++)
				texts << tabs->tabText(i);
			continue;
		}
		if (const QAbstractButton* button = qobject_cast<const QAbstractButton*>(widget))
			texts << button->text();
		const QLabel* label = qobject_cast<const QLabel*>(widget);
		if (label && label->buddy())
			texts << label->text();
		texts << shortcutTexts(widget);
	}
	return texts;
}

// The texts among these that have the same shortcut key as another
static QStringList clashes(const QStringList& texts)
{
	QMap<QString, QStringList> byKey;
	for (const QString& text : texts)
	{
		const QString key = QKeySequence::mnemonic(text).toString();
		if (!key.isEmpty())
			byKey[key] << text;
	}
	QStringList result;
	for (auto it = byKey.constBegin(); it != byKey.constEnd(); ++it)
	{
		if (it.value().size() > 1)
			result << it.key() + ": " + it.value().join(", ");
	}
	return result;
}

// The clashes on each of a wizard's pages, with each of the page's tabs
static QStringList wizardClashes(const QWizard& wizard)
{
	QStringList result;
	const QList<int> ids = wizard.pageIds();
	for (int id : ids)
	{
		const QWizardPage* page = wizard.page(id);
		QStringList texts = shortcutTexts(page);
		if (id != ids.first())
			texts << page->buttonText(QWizard::BackButton);
		if (page->isCommitPage())
			texts << page->buttonText(QWizard::CommitButton);
		else if (id != ids.last())
			texts << page->buttonText(QWizard::NextButton);
		else
			texts << page->buttonText(QWizard::FinishButton) << wizard.button(QWizard::CustomButton1)->text();
		// The program page's own button, beside the others
		if (qobject_cast<const TargetSelectionPage*>(page))
			texts << wizard.button(QWizard::CustomButton2)->text();
		texts << page->buttonText(QWizard::CancelButton);

		QStringList found = clashes(texts);
		for (const QTabWidget* tabs : page->findChildren<QTabWidget*>())
		{
			for (int i = 0; i < tabs->count(); i++)
				found << clashes(texts + shortcutTexts(tabs->widget(i)));
		}
		found.removeDuplicates();
		for (const QString& clash : found)
			result << QString("%1, %2").arg(page->metaObject()->className(), clash);
	}
	return result;
}

class TranslationTests : public QObject
{
	Q_OBJECT

private slots:
	// The wizards' settings are kept apart from MPQDraft's own
	void initTestCase()
	{
		QCoreApplication::setOrganizationName("MPQDraftTests");
		QCoreApplication::setApplicationName("TranslationTests");
		QSettings().clear();
	}

	void cleanupTestCase()
	{
		QSettings().clear();
	}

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

	void shortcutsDontClash_data()
	{
		QTest::addColumn<QString>("code");

		for (const QString &language : QStringList("en") + embeddedLanguages())
			QTest::newRow(qPrintable(language)) << language;
	}

	void shortcutsDontClash()
	{
		QFETCH(QString, code);

		QTranslator qtTranslator, translator;
		if (code != "en")
		{
			QVERIFY(loadQtTranslator(qtTranslator, code, EMBEDDED_QT_TRANSLATIONS));
			QVERIFY(translator.load(":/translations/mpqdraft_" + code + ".qm"));
			QVERIFY(QCoreApplication::installTranslator(&qtTranslator));
			QVERIFY(QCoreApplication::installTranslator(&translator));
		}

		PatchWizard patchWizard;
		SEMPQWizard sempqWizard;
		// Otherwise no shortcut may have been looked at
		QVERIFY(!QKeySequence::mnemonic(patchWizard.buttonText(QWizard::NextButton)).isEmpty());
		// And the dialogs that save what's chosen
		AppSettings::QuickLaunch launch;
		QuickLaunchDialog quickLaunch(launch);
		RememberApplicationDialog remember{AppSettings::RememberedApplication()};
		QStringList found = wizardClashes(patchWizard) + wizardClashes(sempqWizard);
		for (const QDialog* dialog : {(const QDialog*)&quickLaunch, (const QDialog*)&remember})
		{
			for (const QString& clash : clashes(shortcutTexts(dialog)))
				found << QString("%1, %2").arg(dialog->metaObject()->className(), clash);
		}
		QVERIFY2(found.isEmpty(), qPrintable("\n" + found.join("\n")));
	}
};

QTEST_MAIN(TranslationTests)
#include "tst_translations.moc"
