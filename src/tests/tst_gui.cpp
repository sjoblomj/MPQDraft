/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_gui.cpp : Tests of the wizard pages' widgets. The widgets are found by
// object name. The tests keep their settings apart from MPQDraft's own.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <QtTest>
#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include "patchwizard.h"
#include "core/GameData.h"

// The display name of the first supported game component with this shunt count
static QString gameWithShuntCount(int shuntCount)
{
	for (const SupportedGame& game : getSupportedGames())
	{
		for (const GameComponent& component : game.components)
		{
			if (component.shuntCount != shuntCount)
				continue;
			QString name = QString::fromStdString(game.gameName);
			if (game.components.size() != 1)
				name += " - " + QString::fromStdString(component.componentName);
			return name;
		}
	}
	return QString();
}

template <typename T>
static T* child(QWidget& parent, const char* name)
{
	T* widget = parent.findChild<T*>(name);
	if (!widget)
		qFatal("No widget named %s", name);
	return widget;
}

class GuiTests : public QObject
{
	Q_OBJECT

private:
	QTemporaryDir tempDir;

private slots:
	void initTestCase()
	{
		QVERIFY(tempDir.isValid());
		QCoreApplication::setOrganizationName("MPQDraftTests");
		QCoreApplication::setApplicationName("GuiTests");
	}

	void init()
	{
		QSettings().clear();
	}

	void cleanupTestCase()
	{
		QSettings().clear();
	}

	// --- Patch wizard: remembering an application ---------------------------

	void rememberingASupportedGameNeedsAnExecutable()
	{
		TargetSelectionPage page;
		QLineEdit* path = child<QLineEdit>(page, "customTargetPathEdit");
		QComboBox* name = child<QComboBox>(page, "appNameCombo");
		QPushButton* save = child<QPushButton>(page, "saveAppButton");

		name->setCurrentText(gameWithShuntCount(1));
		path->setText("");
		QVERIFY(!save->isEnabled());

		path->setText(tempDir.filePath("Missing.exe"));
		QVERIFY(!save->isEnabled());

		const QString exe = tempDir.filePath("Game.exe");
		QFile file(exe);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.close();
		path->setText(exe);
		QVERIFY(save->isEnabled());
	}

	void rememberingACustomApplicationNeedsAnExecutable()
	{
		TargetSelectionPage page;
		QLineEdit* path = child<QLineEdit>(page, "customTargetPathEdit");
		QComboBox* name = child<QComboBox>(page, "appNameCombo");
		QPushButton* save = child<QPushButton>(page, "saveAppButton");

		name->setCurrentText("My Game");
		path->setText("");
		QVERIFY(!save->isEnabled());
	}
};

QTEST_MAIN(GuiTests)
#include "tst_gui.moc"
