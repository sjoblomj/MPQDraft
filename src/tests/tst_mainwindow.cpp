/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_mainwindow.cpp : Tests of the main window's buttons and their hotkeys, in
// every language MPQDraft has. The tests keep their settings apart from
// MPQDraft's own.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <QtTest>
#include <QApplication>
#include <QImage>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include "app/gui/mainwindow.h"
#include "app/gui/patchwizard.h"
#include "app/gui/sempqwizard.h"
#include "app/gui/helpers/appsettings.h"
#include "app/gui/helpers/buttoncaption.h"
#include "translationlanguages.h"

static QImage captionImage(const QString& caption)
{
	const QSize size(162, 33);
	return buttonCaptionIcon(caption, size).pixmap(size).toImage().convertToFormat(QImage::Format_ARGB32);
}

// Presses a key in the window, closes the wizard it opens, and returns that wizard's class
static QString wizardOpenedBy(MainWindow& window, Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
	QString opened;
	QTimer timer;
	QObject::connect(&timer, &QTimer::timeout, [&opened]() {
		if (QWizard* wizard = qobject_cast<QWizard*>(QApplication::activeModalWidget()))
		{
			opened = wizard->metaObject()->className();
			wizard->reject();
		}
	});
	timer.start(10);
	QTest::keyClick(&window, key, modifiers);
	return opened;
}

class MainWindowTests : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase()
	{
		QCoreApplication::setOrganizationName("MPQDraftTests");
		QCoreApplication::setApplicationName("MainWindowTests");
	}

	void init()
	{
		QSettings().clear();
	}

	void cleanupTestCase()
	{
		QSettings().clear();
	}

	void captionsGiveTheirKey_data()
	{
		QTest::addColumn<QString>("caption");
		QTest::addColumn<int>("key");
		QTest::addColumn<QString>("plain");

		QTest::newRow("in a word") << "Create SE&MPQ" << int(Qt::Key_M) << "Create SEMPQ";
		QTest::newRow("lower case") << "Ladda MPQ-&patch" << int(Qt::Key_P) << "Ladda MPQ-patch";
		QTest::newRow("in brackets") << QString::fromUtf8("SEMPQ 생성(&M)") << int(Qt::Key_M) << QString::fromUtf8("SEMPQ 생성");
		QTest::newRow("none") << "Load" << 0 << "Load";
		QTest::newRow("an ampersand") << "Load && &Patch" << int(Qt::Key_P) << "Load & Patch";
	}

	void captionsGiveTheirKey()
	{
		QFETCH(QString, caption);
		QFETCH(int, key);
		QFETCH(QString, plain);

		QCOMPARE(captionKey(caption), key);
		QCOMPARE(plainCaption(caption), plain);
	}

	// Only a line under the hotkey's letter is added to the caption. The letter
	// is one that no font moves closer to the one before it, as many do with the
	// A after a P: the mark keeps them apart, which moves the whole caption.
	void hotkeyIsUnderlined()
	{
		const QImage plain = captionImage("Load MPQ Patch");
		const QImage underlined = captionImage("Load MPQ Patc&h");
		QCOMPARE(underlined.size(), plain.size());

		QRect changed;
		for (int y = 0; y < plain.height(); y++)
		{
			for (int x = 0; x < plain.width(); x++)
			{
				if (plain.pixel(x, y) != underlined.pixel(x, y))
					changed |= QRect(x, y, 1, 1);
			}
		}
		QVERIFY(!changed.isEmpty());
		QVERIFY(changed.top() > plain.height() / 2);
		QVERIFY(changed.left() > plain.width() / 2);
		QVERIFY(changed.width() < plain.width() / 5);
	}

	void hotkeysWorkInEveryLanguage_data()
	{
		QTest::addColumn<QString>("code");

		const QStringList languages = QStringList("en") + embeddedLanguages();
		QVERIFY(languages.size() > 1);
		for (const QString& language : languages)
			QTest::newRow(qPrintable(language)) << language;
	}

	void hotkeysWorkInEveryLanguage()
	{
		QFETCH(QString, code);
		AppSettings::setLanguage(code);
		MainWindow window;
		window.show();

		const int patchKey = captionKey(MainWindow::tr("Load MPQ &Patch"));
		const int sempqKey = captionKey(MainWindow::tr("Create SE&MPQ"));
		QVERIFY(patchKey != 0);
		QVERIFY(sempqKey != 0);
		QVERIFY(patchKey != sempqKey);
		if (code != "en")
			QVERIFY(MainWindow::tr("Load MPQ &Patch") != "Load MPQ &Patch");

		QCOMPARE(wizardOpenedBy(window, Qt::Key(patchKey)), QString("PatchWizard"));
		QCOMPARE(wizardOpenedBy(window, Qt::Key(sempqKey)), QString("SEMPQWizard"));
		QCOMPARE(wizardOpenedBy(window, Qt::Key(patchKey), Qt::AltModifier), QString("PatchWizard"));

		// Screen readers are given the name without the hotkey's mark
		const QList<QPushButton*> buttons = window.findChildren<QPushButton*>();
		QCOMPARE(buttons.size(), 3);
		for (QPushButton* button : buttons)
		{
			QVERIFY(!button->accessibleName().isEmpty());
			QVERIFY(!button->accessibleName().contains('&'));
			QVERIFY(!button->accessibleName().contains('('));
		}
	}
};

QTEST_MAIN(MainWindowTests)
#include "tst_mainwindow.moc"
