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
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include "patchwizard.h"
#include "sempqwizard.h"
#include "pluginpage.h"
#include "droppedfiles.h"
#include "mpqfiles.h"
#include "ansilengthvalidator.h"
#include <QWizard>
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

static void select(QListWidget* list, const QString& text)
{
	const QList<QListWidgetItem*> items = list->findItems(text, Qt::MatchExactly);
	QCOMPARE(items.size(), 1);
	list->setCurrentItem(items[0]);
}

class GuiTests : public QObject
{
	Q_OBJECT

private:
	QTemporaryDir tempDir;

	QString createFile(const QString& name)
	{
		const QString path = QDir::toNativeSeparators(tempDir.filePath(name));
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test file");
		file.write("x");
		return path;
	}

	// A copy of the test plugin, under a name of its own
	QString createPlugin(const QString& name)
	{
		const QString path = QDir::toNativeSeparators(tempDir.filePath(name));
		QFile::remove(path);
		if (!QFile::copy(QCoreApplication::applicationDirPath() + "/TestPlugin.dll", path))
			qFatal("Could not copy the test plugin");
		return path;
	}

	// The ticked entries of the MPQ list, which shows the paths
	static QStringList checkedItems(QListWidget* list)
	{
		QStringList result;
		for (int i = 0; i < list->count(); ++i)
		{
			if (list->item(i)->checkState() == Qt::Checked)
				result << list->item(i)->text();
		}
		return result;
	}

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

	// --- SEMPQ wizard: custom registry shunt count ---------------------------

	void customRegistryShuntCountFollowsTheSelectedGame()
	{
		SEMPQTargetPage page;
		QListWidget* games = child<QListWidget>(page, "gameList");
		QSpinBox* shuntCount = child<QSpinBox>(page, "customRegShuntCountSpinBox");

		select(games, gameWithShuntCount(1));
		QCOMPARE(shuntCount->value(), 1);

		select(games, gameWithShuntCount(0));
		QCOMPARE(shuntCount->value(), 0);
	}

	void savedCustomRegistryShuntCountIsKept()
	{
		QSettings settings;
		settings.setValue("SEMPQWizard/Target/selectedGame", gameWithShuntCount(0));
		settings.setValue("SEMPQWizard/Target/customRegShuntCount", 3);
		settings.sync();

		SEMPQTargetPage page;
		page.initializePage();
		QCOMPARE(child<QSpinBox>(page, "customRegShuntCountSpinBox")->value(), 3);
	}

	// --- SEMPQ wizard: name ----------------------------------------------------

	void sempqNameStopsAt31Bytes()
	{
		SEMPQSettingsPage page;
		QLineEdit* name = child<QLineEdit>(page, "sempqNameEdit");

		QTest::keyClicks(name, QString(40, 'a'));
		QCOMPARE(name->text(), QString(31, 'a'));
	}

	// Korean takes 2 bytes a character in code page 949, so 15 of them fit
	void sempqNameIsMeasuredInTheCodePage_data()
	{
		const QString korean = QString::fromUtf8("\xEA\xB0\x80");  // 가
		const QString full = korean.repeated(15);

		QTest::addColumn<QString>("before");
		QTest::addColumn<int>("cursor");
		QTest::addColumn<QString>("inserted");
		QTest::addColumn<QString>("expected");
		QTest::addColumn<int>("expectedCursor");

		QTest::newRow("fits") << korean.repeated(14) << 14 << korean << full << 15;
		QTest::newRow("typed at the end") << full << 15 << korean << full << 15;
		QTest::newRow("typed in the middle") << full << 5 << korean << full << 5;
		QTest::newRow("last byte") << full << 15 << QString("a") << full + "a" << 16;
		QTest::newRow("pasted") << QString("ab") << 1 << korean.repeated(20)
			<< "a" + korean.repeated(14) + "b" << 15;
	}

	void sempqNameIsMeasuredInTheCodePage()
	{
		QFETCH(QString, before);
		QFETCH(int, cursor);
		QFETCH(QString, inserted);
		QFETCH(QString, expected);
		QFETCH(int, expectedCursor);

		AnsiLengthValidator validator(31, 949);
		QString text = before;
		text.insert(cursor, inserted);
		int pos = cursor + inserted.size();

		QCOMPARE(validator.validate(text, pos), QValidator::Acceptable);
		QCOMPARE(text, expected);
		QCOMPARE(pos, expectedCursor);
	}

	// --- Files dropped on MPQDraft -------------------------------------------

	void droppedFilesAreSortedByExtension()
	{
		const QString mpq = createFile("mod.mpq");
		const QString upperMpq = createFile("MOD2.MPQ");
		const QString plugin = createFile("plugin.qdp");
		const QString text = createFile("readme.txt");

		const DroppedFiles files = findDroppedFiles({mpq, text, plugin, upperMpq, "-window"});
		QCOMPARE(files.mpqs, QStringList({mpq, upperMpq}));
		QCOMPARE(files.plugins, QStringList({plugin}));
		QVERIFY(!files.isEmpty());
	}

	// Diablo II Mod Manager files are MPQs
	void droppedD2MFilesAreMPQs()
	{
		const QString d2m = createFile("mod.d2m");
		const QString upperD2m = createFile("MOD2.D2M");
		const DroppedFiles files = findDroppedFiles({d2m, upperD2m});
		QCOMPARE(files.mpqs, QStringList({d2m, upperD2m}));
		QVERIFY(files.plugins.isEmpty());
	}

	void mpqFilesAreRecognisedByExtension()
	{
		QVERIFY(isMPQFileName("mod.mpq"));
		QVERIFY(isMPQFileName("C:\\Mods\\MOD.MPQ"));
		QVERIFY(isMPQFileName("mod.d2m"));
		QVERIFY(isMPQFileName("MOD.D2M"));
		QVERIFY(!isMPQFileName("plugin.qdp"));
		QVERIFY(!isMPQFileName("mpq"));
		QVERIFY(!isMPQFileName("mod.mpq.txt"));
	}

	void mpqFoldersListMPQAndD2MFiles()
	{
		QTemporaryDir folder;
		QVERIFY(folder.isValid());
		for (const char* name : {"a.mpq", "b.D2M", "c.txt", "d.qdp", "e.MPQ"})
		{
			QFile file(folder.filePath(name));
			QVERIFY(file.open(QIODevice::WriteOnly));
		}
		QVERIFY(QDir(folder.path()).mkdir("f.mpq"));  // A folder, not a file

		QStringList found = mpqFilesInFolder(folder.path());
		found.sort(Qt::CaseInsensitive);
		QCOMPARE(found, QStringList({folder.filePath("a.mpq"), folder.filePath("b.D2M"), folder.filePath("e.MPQ")}));
	}

	void droppedFilesMustExist()
	{
		const DroppedFiles files = findDroppedFiles({tempDir.filePath("missing.mpq"), tempDir.filePath("missing.qdp")});
		QVERIFY(files.isEmpty());
	}

	void droppedFilesGetFullNativePaths()
	{
		const QString mpq = createFile("relative.mpq");
		const QString oldDir = QDir::currentPath();
		QDir::setCurrent(tempDir.path());
		const DroppedFiles files = findDroppedFiles({"relative.mpq"});
		QDir::setCurrent(oldDir);
		QCOMPARE(files.mpqs, QStringList({mpq}));
	}

	void droppedFilesWithNonAsciiNamesAreKept()
	{
		const QString mpq = createFile(QString::fromWCharArray(L"\u00e5\u65e5.mpq"));
		QCOMPARE(findDroppedFiles({mpq}).mpqs, QStringList({mpq}));
	}

	void droppedMPQsAreAddedTicked()
	{
		const QString remembered = createFile("remembered.mpq");
		const QString dropped = createFile("dropped.mpq");
		const QString droppedAgain = createFile("listed.mpq");

		QSettings settings;
		settings.setValue("PatchWizard/MPQ/mpqs/0/path", remembered);
		settings.setValue("PatchWizard/MPQ/mpqs/0/checked", true);
		settings.setValue("PatchWizard/MPQ/mpqs/1/path", droppedAgain);
		settings.setValue("PatchWizard/MPQ/mpqs/1/checked", false);
		settings.sync();

		QWizard wizard;
		wizard.setWindowTitle("MPQDraft Patch Wizard");
		MPQSelectionPage* page = new MPQSelectionPage;
		wizard.addPage(page);
		page->setFilesToAdd({dropped, droppedAgain});
		wizard.restart();

		QListWidget* list = child<QListWidget>(*page, "mpqListWidget");
		QCOMPARE(list->count(), 3);
		QCOMPARE(list->item(2)->text(), dropped);
		QCOMPARE(checkedItems(list), QStringList({remembered, droppedAgain, dropped}));

		// Remembered for next time, as with the Add button
		QCOMPARE(QSettings().value("PatchWizard/MPQ/mpqs/2/path").toString(), dropped);
	}

	void droppedPluginsAreAddedTicked()
	{
		const QString plugin = createPlugin("dropped.qdp");

		QWizard wizard;
		wizard.setWindowTitle("MPQDraft Patch Wizard");
		PluginPage* page = new PluginPage;
		wizard.addPage(page);
		page->setFilesToAdd({plugin});
		wizard.restart();

		QListWidget* list = child<QListWidget>(*page, "pluginListWidget");
		QCOMPARE(list->count(), 1);
		QCOMPARE(list->item(0)->data(Qt::UserRole).toString(), plugin);
		QCOMPARE(list->item(0)->checkState(), Qt::Checked);
		QCOMPARE(page->getSelectedPluginPaths().size(), (size_t)1);
	}

	void patchWizardPassesDroppedFilesToItsPages()
	{
		DroppedFiles files;
		files.mpqs << createFile("wizard.mpq");
		files.plugins << createPlugin("wizard.qdp");

		PatchWizard wizard;
		wizard.addDroppedFiles(files);

		MPQSelectionPage* mpqPage = wizard.findChild<MPQSelectionPage*>();
		PluginPage* pluginPage = wizard.findChild<PluginPage*>();
		QVERIFY(mpqPage && pluginPage);
		mpqPage->initializePage();
		pluginPage->initializePage();

		QCOMPARE(mpqPage->getSelectedMPQs(), files.mpqs);
		QCOMPARE(pluginPage->getSelectedPluginPaths(), std::vector<std::string>({files.plugins[0].toStdString()}));
	}

	void droppedFilesAreOnlyAddedOnce()
	{
		const QString dropped = createFile("once.mpq");

		QWizard wizard;
		wizard.setWindowTitle("MPQDraft Patch Wizard");
		MPQSelectionPage* page = new MPQSelectionPage;
		wizard.addPage(page);
		page->setFilesToAdd({dropped});
		wizard.restart();

		// Coming back to the page, after the user unticked it
		QListWidget* list = child<QListWidget>(*page, "mpqListWidget");
		list->item(0)->setCheckState(Qt::Unchecked);
		wizard.restart();
		QCOMPARE(list->item(0)->checkState(), Qt::Unchecked);
	}

	// --- Adding a file that's already listed ----------------------------------

	void mpqAddedAgainIsTicked_data()
	{
		QTest::addColumn<bool>("forwardSlashes");
		QTest::newRow("same path") << false;
		QTest::newRow("from a file dialog") << true;
	}

	void mpqAddedAgainIsTicked()
	{
		QFETCH(bool, forwardSlashes);
		const QString listed = createFile("again.mpq");

		QSettings settings;
		settings.setValue("PatchWizard/MPQ/mpqs/0/path", listed);
		settings.setValue("PatchWizard/MPQ/mpqs/0/checked", false);
		settings.sync();

		QWizard wizard;
		wizard.setWindowTitle("MPQDraft Patch Wizard");
		MPQSelectionPage* page = new MPQSelectionPage;
		wizard.addPage(page);
		wizard.restart();

		QListWidget* list = child<QListWidget>(*page, "mpqListWidget");
		QCOMPARE(checkedItems(list), QStringList());

		page->addMPQs({forwardSlashes ? QDir::fromNativeSeparators(listed) : listed});
		QCOMPARE(list->count(), 1);
		QCOMPARE(checkedItems(list), QStringList({listed}));
		QVERIFY(QSettings().value("PatchWizard/MPQ/mpqs/0/checked").toBool());
	}

	void pluginAddedAgainIsTicked_data()
	{
		QTest::addColumn<bool>("forwardSlashes");
		QTest::newRow("same path") << false;
		QTest::newRow("from a file dialog") << true;
	}

	void pluginAddedAgainIsTicked()
	{
		QFETCH(bool, forwardSlashes);
		const QString plugin = createPlugin("again.qdp");

		QSettings settings;
		settings.setValue("PatchWizard/Plugin/plugins/0/path", plugin);
		settings.setValue("PatchWizard/Plugin/plugins/0/checked", false);
		settings.sync();

		QWizard wizard;
		wizard.setWindowTitle("MPQDraft Patch Wizard");
		PluginPage* page = new PluginPage;
		wizard.addPage(page);
		wizard.restart();

		QListWidget* list = child<QListWidget>(*page, "pluginListWidget");
		QCOMPARE(list->count(), 1);
		QCOMPARE(list->item(0)->checkState(), Qt::Unchecked);

		page->addPlugins({forwardSlashes ? QDir::fromNativeSeparators(plugin) : plugin});
		QCOMPARE(list->count(), 1);
		QCOMPARE(list->item(0)->checkState(), Qt::Checked);
		QVERIFY(QSettings().value("PatchWizard/Plugin/plugins/0/checked").toBool());
	}
};

QTEST_MAIN(GuiTests)
#include "tst_gui.moc"
