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
#include <QTreeWidget>
#include <QDropEvent>
#include <QMimeData>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include "tests/testsettings.h"
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QTabWidget>
#include <QTextEdit>
#include <QImage>
#include <QImageReader>
#include <QSignalSpy>
#include <QMessageBox>
#include <QAbstractButton>
#include <functional>
#include "app/gui/patchwizard.h"
#include "app/gui/sempqwizard.h"
#include "app/gui/pluginpage.h"
#include "app/gui/helpers/droppedfiles.h"
#include "app/gui/helpers/mpqfiles.h"
#include "app/gui/helpers/ansilengthvalidator.h"
#include "app/gui/helpers/highdpi.h"
#include "app/gui/helpers/wizardwidgets.h"
#include "app/gui/helpers/patchoptionswidget.h"
#include "app/gui/rememberapplicationdialog.h"
#include "app/gui/helpers/pathlabel.h"
#include <QClipboard>
#include <QMenu>
#include <memory>
#include "core/PatcherFlags.h"
#include <QCheckBox>
#include <QLabel>
#include <QAbstractItemView>
#include <QPainter>
#include <QWizard>
#include "core/GameData.h"
#include "core/GameDetection.h"
#include "app/gui/helpers/gamedata_qt.h"
#include "tests/testpe.h"

// A supported game's component as it's named in the GUI: "Game - Component",
// or the game's name alone for a game of one component
static QString componentName(const SupportedGame& game, const GameComponent& component)
{
	QString name = QString::fromStdString(game.gameName);
	if (game.components.size() != 1)
		name += " - " + QString::fromStdString(component.componentName);
	return name;
}

// The display name of the first supported game component with this shunt count
static QString gameWithShuntCount(int shuntCount)
{
	for (const SupportedGame& game : getSupportedGames())
	{
		for (const GameComponent& component : game.components)
		{
			if (component.shuntCount == shuntCount)
				return componentName(game, component);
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

public:
	// Run the wizards as MPQDraft does, scaled to the screen
	static void initMain() { enableHighDpiScaling(); }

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

	// A new-style plugin that has only its description, which MPQDraft lists
	// without running it, so on any system (testpe.h)
	QString createPlugin(const QString& name)
	{
		const QString path = QDir::toNativeSeparators(tempDir.filePath(name));
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create the test plugin");
		file.write(makeTestPE({{10, "MPQDRAFT_PLUGIN", "id=org.mpqdraft.gui\nname=GUI test plugin\n"}}));
		return path;
	}

	// The ticked MPQs of the MPQ list, outside folders, which shows their paths
	static QStringList checkedItems(QTreeWidget* list)
	{
		QStringList result;
		for (int i = 0; i < list->topLevelItemCount(); ++i)
		{
			if (list->topLevelItem(i)->checkState(0) == Qt::Checked)
				result << list->topLevelItem(i)->text(0);
		}
		return result;
	}

	// A new, empty folder in the temporary folder
	QString createFolder(const QString& name)
	{
		const QString path = QDir::toNativeSeparators(tempDir.filePath(name));
		QDir(path).removeRecursively();
		if (!QDir().mkpath(path))
			qFatal("Could not create a test folder");
		return path;
	}

	QString createFileIn(const QString& folder, const QString& name)
	{
		const QString path = QDir::toNativeSeparators(folder + "/" + name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test file");
		file.write("x");
		return path;
	}

	// The MPQ page in a wizard of its own, shown as when the user gets to it
	static MPQSelectionPage* showMPQPage(QWizard& wizard)
	{
		wizard.setWindowTitle("MPQDraft Patch Wizard");
		MPQSelectionPage* page = new MPQSelectionPage;
		wizard.addPage(page);
		wizard.restart();
		return page;
	}

	static QTreeWidget* mpqList(MPQSelectionPage* page)
	{
		return child<QTreeWidget>(*page, "mpqListWidget");
	}

	// The file names of a folder entry's MPQs, in the order listed
	static QStringList namesIn(QTreeWidgetItem* folder)
	{
		QStringList result;
		for (int i = 0; i < folder->childCount(); ++i)
			result << folder->child(i)->text(0);
		return result;
	}

	static void click(MPQSelectionPage* page, const char* button)
	{
		QPushButton* b = child<QPushButton>(*page, button);
		QVERIFY(b->isEnabled());
		b->click();
	}

	static void selectOnly(QTreeWidget* list, QTreeWidgetItem* item)
	{
		list->clearSelection();
		list->setCurrentItem(item);
		item->setSelected(true);
	}

	// The wizard on its program page, with the custom tab
	static void showCustomTab(PatchWizard& wizard)
	{
		wizard.setAttribute(Qt::WA_DontShowOnScreen);
		wizard.show();
		wizard.next();
		child<QTabWidget>(wizard, "targetTabs")->setCurrentIndex(TargetSelectionPage::CustomTab);
	}

	// Opens the dialog of the button, and does this in it once it's open
	static void inRememberDialog(PatchWizard& wizard, const std::function<void(RememberApplicationDialog&)>& action)
	{
		QTimer::singleShot(0, &wizard, [&wizard, action]() {
			RememberApplicationDialog* dialog = wizard.findChild<RememberApplicationDialog*>();
			if (!dialog)
				qFatal("No Remember Application dialog");
			action(*dialog);
			if (dialog->isVisible())
				dialog->reject();
		});
		wizard.button(QWizard::CustomButton2)->click();
	}

	// Answers the next message box, and says whether there was one
	static void answer(QMessageBox::StandardButton button, bool* asked = nullptr)
	{
		QTimer::singleShot(0, [button, asked]() {
			QMessageBox* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
			if (asked)
				*asked = box != nullptr;
			if (box)
				box->button(button)->click();
		});
	}

	static AppSettings::RememberedApplication programAt(const QString& path)
	{
		AppSettings::RememberedApplication application;
		application.executablePath = path;
		application.parameters = "-kept";
		application.shuntCount = 3;
		application.extendedRedir = false;
		application.noSpawning = true;
		return application;
	}

private slots:
	// Every icon the game table names is among the GUI's resources
	void everyGameIconIsAResource()
	{
		for (const SupportedGame& game : getSupportedGames())
		{
			QVERIFY2(QFile::exists(gameIconPath(game.iconName)), qPrintable(gameIconPath(game.iconName)));
			for (const GameComponent& component : game.components)
				QVERIFY2(QFile::exists(getIconPath(component)), qPrintable(getIconPath(component)));
		}
	}

	// A remembered application's own icon, or else its game's
	void anApplicationsIconIsItsOwnOrElseItsGames()
	{
		ApplicationData app;
		QCOMPARE(applicationIconPath(app), QString());
		app.iconName = "blizzard/Diablo";
		QCOMPARE(applicationIconPath(app), QString(":/icons/blizzard/Diablo.ico"));
		app.iconPath = "C:\\Mine.ico";
		QCOMPARE(applicationIconPath(app), QString("C:\\Mine.ico"));
	}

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

	// --- Patch wizard: the custom tab's game defaults -----------------------

	// None first, with a blank icon so the names stay in line, then every
	// supported game with its own
	void theCustomTabOffersEveryGamesDefaults()
	{
		TargetSelectionPage page;
		QComboBox* games = child<QComboBox>(page, "customDefaultsCombo");
		QCOMPARE(games->currentIndex(), 0);
		QCOMPARE(games->itemText(0), QString("None"));
		const QImage none = games->itemIcon(0).pixmap(16, 16).toImage();
		QVERIFY(!none.isNull());
		for (int y = 0; y < none.height(); ++y)
			for (int x = 0; x < none.width(); ++x)
				QCOMPARE(none.pixelColor(x, y).alpha(), 0);

		int row = 1;
		for (const SupportedGame& game : getSupportedGames())
		{
			for (const GameComponent& component : game.components)
			{
				QCOMPARE(games->itemText(row), componentName(game, component));
				QCOMPARE(games->itemIcon(row).pixmap(16, 16).toImage(), QIcon(getIconPath(component)).pixmap(16, 16).toImage());
				row++;
			}
		}
		QCOMPARE(games->count(), row);
	}

	// As the Detected Games tab has the game, so with a shunt count of 0, as the
	// table's is for SEMPQs, and the parameters it always has to be started with
	void choosingAGameFillsInItsDefaults()
	{
		TargetSelectionPage page;
		QComboBox* games = child<QComboBox>(page, "customDefaultsCombo");
		PatchOptionsWidget* options = child<PatchOptionsWidget>(page, "customOptions");

		int row = 1;
		for (const SupportedGame& game : getSupportedGames())
		{
			for (const GameComponent& component : game.components)
			{
				const PatchTarget detected = supportedGameApplication(game, component, "Game.exe").target;
				const bool noSpawning = (detected.flags & MPQD_NO_SPAWNING) != 0;
				const bool extendedRedir = (detected.flags & MPQD_EXTENDED_REDIR) != 0;
				options->setParameters("-mine");
				options->setShuntCount(component.shuntCount + 1);
				options->setNoSpawning(!noSpawning);
				options->setExtendedRedir(!extendedRedir);

				games->setCurrentIndex(row);
				const QString name = componentName(game, component);
				QCOMPARE(options->parameters(), QString::fromStdString(component.parameters));
				QVERIFY2(options->shuntCount() == 0, qPrintable(name));
				QVERIFY2(options->noSpawning() == noSpawning, qPrintable(name));
				QVERIFY2(options->extendedRedir() == extendedRedir, qPrintable(name));
				QCOMPARE(games->currentIndex(), row);
				row++;
			}
		}
	}

	// The game stays chosen only while its defaults are what's entered, and
	// None leaves what's entered as it is
	void changingAnOptionLeavesTheGamesDefaults()
	{
		TargetSelectionPage page;
		QComboBox* games = child<QComboBox>(page, "customDefaultsCombo");
		PatchOptionsWidget* options = child<PatchOptionsWidget>(page, "customOptions");

		games->setCurrentIndex(1);
		const int shuntCount = options->shuntCount();
		options->setShuntCount(shuntCount + 1);
		QCOMPARE(games->currentIndex(), 0);
		QCOMPARE(options->shuntCount(), shuntCount + 1);

		games->setCurrentIndex(1);
		games->setCurrentIndex(0);
		QCOMPARE(options->shuntCount(), shuntCount);
	}

	// Beside the dropdown, as the options below have theirs
	void theGameDefaultsAreExplainedByAHelpButton()
	{
		TargetSelectionPage page;
		QComboBox* games = child<QComboBox>(page, "customDefaultsCombo");
		QLabel* help = child<QLabel>(page, "customDefaultsHelp");
		QVERIFY(!help->toolTip().isEmpty());
		QCOMPARE(games->toolTip(), QString());
		QCOMPARE(help->parentWidget(), games->parentWidget());
	}

	// --- Patch wizard: remembering an application ---------------------------

	// On the custom tab only, for a program that's there, left of the buttons
	// that go through the pages, as Add to Quick Launch is
	void theRememberButtonIsOnTheCustomTabForAProgramThatIsThere()
	{
		PatchWizard wizard;
		wizard.setAttribute(Qt::WA_DontShowOnScreen);
		wizard.show();
		QAbstractButton* button = wizard.button(QWizard::CustomButton2);
		QVERIFY(!button->isVisible());

		wizard.next();
		QTabWidget* tabs = child<QTabWidget>(wizard, "targetTabs");
		tabs->setCurrentIndex(TargetSelectionPage::DetectedTab);
		QVERIFY(!button->isVisible());
		tabs->setCurrentIndex(TargetSelectionPage::CustomTab);
		QVERIFY(button->isVisible());

		QLineEdit* path = child<QLineEdit>(wizard, "customTargetPathEdit");
		path->setText("");
		QVERIFY(!button->isEnabled());
		path->setText(tempDir.filePath("Missing.exe"));
		QVERIFY(!button->isEnabled());
		path->setText(createFile("Game.exe"));
		QVERIFY(button->isEnabled());

		QCoreApplication::processEvents();
		QVERIFY(button->geometry().right() < wizard.button(QWizard::BackButton)->geometry().left());

		wizard.next();
		QVERIFY(!button->isVisible());
	}

	// The path is restored with the page, and Save used to stay disabled until it was edited
	void aRestoredPathCanBeRemembered()
	{
		AppSettings::PatchTargetPage saved;
		saved.currentTab = TargetSelectionPage::CustomTab;
		saved.customTargetPath = createFile("Restored.exe");
		AppSettings::setPatchTargetPage(saved);

		PatchWizard wizard;
		wizard.setAttribute(Qt::WA_DontShowOnScreen);
		wizard.show();
		wizard.next();
		QCOMPARE(child<QLineEdit>(wizard, "customTargetPathEdit")->text(), saved.customTargetPath);
		QVERIFY(wizard.button(QWizard::CustomButton2)->isVisible());
		QVERIFY(wizard.button(QWizard::CustomButton2)->isEnabled());
	}

	// Both save what's chosen for later
	void rememberingAndAddingToQuickLaunchHaveTheSameIcon()
	{
		PatchWizard wizard;
		const QImage wanted = QIcon(":/icons/save-to-list.svg").pixmap(32, 32).toImage();
		QVERIFY(!wanted.isNull());
		QCOMPARE(wizard.button(QWizard::CustomButton1)->icon().pixmap(32, 32).toImage(), wanted);
		QCOMPARE(wizard.button(QWizard::CustomButton2)->icon().pixmap(32, 32).toImage(), wanted);
	}

	// The game whose defaults are chosen, if any
	void theRememberedNameStartsAsTheChosenGames()
	{
		PatchWizard wizard;
		showCustomTab(wizard);
		child<QLineEdit>(wizard, "customTargetPathEdit")->setText(createFile("Named.exe"));
		QComboBox* games = child<QComboBox>(wizard, "customDefaultsCombo");

		QString name = "unset";
		inRememberDialog(wizard, [&name](RememberApplicationDialog& dialog) {
			name = child<QComboBox>(dialog, "appNameCombo")->currentText();
		});
		QCOMPARE(name, QString());

		games->setCurrentIndex(1);
		inRememberDialog(wizard, [&name](RememberApplicationDialog& dialog) {
			name = child<QComboBox>(dialog, "appNameCombo")->currentText();
		});
		QCOMPARE(name, games->itemText(1));
	}

	// What's entered on the tab, under the name given, and listed with the
	// detected games at once. A slash or backslash in the name used to store
	// the application under groups of its own.
	void aRememberedApplicationIsSavedAndListed()
	{
		PatchWizard wizard;
		showCustomTab(wizard);
		const QString exe = createFile("Slashed.exe");
		child<QLineEdit>(wizard, "customTargetPathEdit")->setText(exe);
		PatchOptionsWidget* options = child<PatchOptionsWidget>(wizard, "customOptions");
		options->setParameters("-kept");
		options->setShuntCount(3);
		options->setExtendedRedir(false);
		options->setNoSpawning(true);

		const QStringList appNames = {"AC/DC Game", "Back\\slash Game", "100% Game"};
		for (const QString& appName : appNames)
		{
			inRememberDialog(wizard, [appName](RememberApplicationDialog& dialog) {
				child<QComboBox>(dialog, "appNameCombo")->setCurrentText(appName);
				QPushButton* save = child<QPushButton>(dialog, "saveAppButton");
				QVERIFY(save->isEnabled());
				save->click();
			});
		}

		QStringList names;
		for (const AppSettings::RememberedApplication& application : AppSettings::rememberedApplications())
		{
			names << application.name;
			QCOMPARE(application.executablePath, exe);
			QCOMPARE(application.parameters, QString("-kept"));
			QCOMPARE(application.shuntCount, 3);
			QVERIFY(!application.extendedRedir);
			QVERIFY(application.noSpawning);
		}
		names.sort();
		QStringList wanted = appNames;
		wanted.sort();
		QCOMPARE(names, wanted);

		QListWidget* listed = child<QListWidget>(wizard, "gameList");
		for (const QString& appName : appNames)
			QCOMPARE(listed->findItems(appName, Qt::MatchExactly).size(), 1);
		QCOMPARE(listed->findItems("AC", Qt::MatchExactly).size(), 0);

		// One that's listed now is only replaced if the user says so
		bool asked = false;
		inRememberDialog(wizard, [&asked](RememberApplicationDialog& dialog) {
			child<QComboBox>(dialog, "appNameCombo")->setCurrentText("ac/dc game");
			answer(QMessageBox::No, &asked);
			child<QPushButton>(dialog, "saveAppButton")->click();
			QVERIFY(dialog.isVisible());
		});
		QVERIFY(asked);
	}

	// --- The Remember Application dialog ------------------------------------

	void theDialogKeepsTheProgramAndItsOptions()
	{
		const QString folder = createFolder("keptapp");
		const AppSettings::RememberedApplication program = programAt(createFileIn(folder, "Kept.exe"));
		RememberApplicationDialog dialog(program);
		child<QComboBox>(dialog, "appNameCombo")->setCurrentText("  Kept Game ");
		QImage image(16, 16, QImage::Format_RGB32);
		image.fill(Qt::red);
		const QString png = folder + "/icon.png";
		QVERIFY(image.save(png));
		child<QLineEdit>(dialog, "appIconEdit")->setText(png);

		const AppSettings::RememberedApplication application = dialog.application();
		QCOMPARE(application.name, QString("Kept Game"));
		QCOMPARE(application.iconPath, png);
		QCOMPARE(application.executablePath, program.executablePath);
		QCOMPARE(application.parameters, QString("-kept"));
		QCOMPARE(application.shuntCount, 3);
		QVERIFY(!application.extendedRedir);
		QVERIFY(application.noSpawning);
	}

	void rememberingNeedsANameAndAProgram()
	{
		RememberApplicationDialog dialog(programAt(createFile("Named.exe")));
		QComboBox* name = child<QComboBox>(dialog, "appNameCombo");
		QPushButton* save = child<QPushButton>(dialog, "saveAppButton");
		name->setCurrentText("  ");
		QVERIFY(!save->isEnabled());
		name->setCurrentText("Named Game");
		QVERIFY(save->isEnabled());
		name->setCurrentText(gameWithShuntCount(1));
		QVERIFY(save->isEnabled());

		RememberApplicationDialog missing(programAt(tempDir.filePath("Missing.exe")));
		child<QComboBox>(missing, "appNameCombo")->setCurrentText("Named Game");
		QVERIFY(!child<QPushButton>(missing, "saveAppButton")->isEnabled());
	}

	// Whatever its case, as the registry doesn't tell them apart
	void aListedNameIsOnlyReplacedIfTheUserSaysSo()
	{
		RememberApplicationDialog dialog(programAt(createFile("Listed.exe")), {"My Game", "Other Game"});
		dialog.setAttribute(Qt::WA_DontShowOnScreen);
		dialog.show();
		QComboBox* name = child<QComboBox>(dialog, "appNameCombo");
		QPushButton* save = child<QPushButton>(dialog, "saveAppButton");

		name->setCurrentText("MY GAME");
		bool asked = false;
		answer(QMessageBox::No, &asked);
		save->click();
		QVERIFY(asked);
		QVERIFY(dialog.isVisible());

		answer(QMessageBox::Yes, &asked);
		save->click();
		QVERIFY(asked);
		QCOMPARE(dialog.result(), (int)QDialog::Accepted);

		RememberApplicationDialog unlisted(programAt(createFile("Unlisted.exe")), {"My Game"});
		unlisted.setAttribute(Qt::WA_DontShowOnScreen);
		unlisted.show();
		child<QComboBox>(unlisted, "appNameCombo")->setCurrentText("New Game");
		answer(QMessageBox::No, &asked);
		child<QPushButton>(unlisted, "saveAppButton")->click();
		QCOMPARE(unlisted.result(), (int)QDialog::Accepted);
		QCoreApplication::processEvents();
		QVERIFY(!asked);
	}

	// A supported game's too, which is then listed with it
	void anIconCanBeChosenForAnyName()
	{
		const QString folder = createFolder("anyicon");
		RememberApplicationDialog dialog(programAt(createFileIn(folder, "Game.exe")));
		QComboBox* name = child<QComboBox>(dialog, "appNameCombo");
		QLineEdit* icon = child<QLineEdit>(dialog, "appIconEdit");
		QLabel* preview = child<QLabel>(dialog, "appIconPreview");
		QImage image(64, 64, QImage::Format_RGB32);
		image.fill(Qt::red);
		const QString png = folder + "/icon.png";
		QVERIFY(image.save(png));

		name->setCurrentText(name->itemText(0));
		QVERIFY(icon->isVisibleTo(&dialog));
		QVERIFY(child<QPushButton>(dialog, "saveAppButton")->isEnabled());
		icon->setText(png);
		QCOMPARE(preview->grab().toImage().pixelColor(preview->rect().center()), QColor(Qt::red));
		name->setCurrentText("My Game");
		name->setCurrentText(name->itemText(0));
		QCOMPARE(icon->text(), png);
		QCOMPARE(dialog.application().iconPath, png);
	}

	// It used to be saved, and the application listed with an empty icon
	void anApplicationsIconHasToBeAnImage()
	{
		const QString folder = createFolder("appicon");
		RememberApplicationDialog dialog(programAt(createFileIn(folder, "Game.exe")));
		child<QComboBox>(dialog, "appNameCombo")->setCurrentText("My Game");
		QPushButton* save = child<QPushButton>(dialog, "saveAppButton");
		QLineEdit* icon = child<QLineEdit>(dialog, "appIconEdit");
		QLabel* preview = child<QLabel>(dialog, "appIconPreview");
		QVERIFY(save->isEnabled());

		QImage image(64, 64, QImage::Format_RGB32);
		image.fill(Qt::red);
		const QString png = folder + "/icon.png";
		QVERIFY(image.save(png));
		icon->setText(png);
		QVERIFY(save->isEnabled());
		QCOMPARE(icon->toolTip(), QString());
		QCOMPARE(preview->grab().toImage().pixelColor(preview->rect().center()), QColor(Qt::red));

		// The last icon isn't left beside one that can't be used
		icon->setText(createFileIn(folder, "notanimage.png"));
		QVERIFY(!save->isEnabled());
		QCOMPARE(icon->toolTip(), QString("The file isn't an image MPQDraft can show"));
		QVERIFY(preview->grab().toImage().pixelColor(preview->rect().center()) != QColor(Qt::red));

		icon->clear();
		QVERIFY(save->isEnabled());
	}

	// The chosen game's icon is already shown beside the name
	void theSupportedGamesNamesHaveIconsOnlyInTheDropdown()
	{
		RememberApplicationDialog dialog(programAt(createFile("Game.exe")));
		QComboBox* name = child<QComboBox>(dialog, "appNameCombo");

		int row = 0;
		for (const SupportedGame& game : getSupportedGames())
		{
			for (const GameComponent& component : game.components)
			{
				QStyleOptionViewItem option;
				option.initFrom(name->view());
				option.widget = name->view();
				option.decorationSize = name->iconSize();
				option.state = QStyle::State_Enabled;
				const QModelIndex index = name->model()->index(row, name->modelColumn());
				option.rect = QRect(QPoint(0, 0), name->itemDelegate()->sizeHint(option, index).expandedTo(QSize(300, 1)));
				QImage drawn(option.rect.size(), QImage::Format_ARGB32_Premultiplied);
				drawn.fill(Qt::white);
				QImage wanted = drawn;
				{
					QPainter painter(&drawn);
					name->itemDelegate()->paint(&painter, option, index);
				}

				// The icon alone, where the style puts an item's icon
				const QIcon icon(getIconPath(component));
				QStyleOptionViewItem withIcon(option);
				withIcon.features |= QStyleOptionViewItem::HasDecoration | QStyleOptionViewItem::HasDisplay;
				withIcon.icon = icon;
				withIcon.text = name->itemText(row);
				const QRect iconRect = name->view()->style()->subElementRect(QStyle::SE_ItemViewItemDecoration, &withIcon, name->view());
				{
					QPainter painter(&wanted);
					icon.paint(&painter, iconRect, option.decorationAlignment);
				}
				QVERIFY(!icon.isNull() && !iconRect.isEmpty());
				QVERIFY2(drawn.copy(iconRect) == wanted.copy(iconRect), qPrintable(name->itemText(row)));

				// The combo box itself shows the current item's icon, if it has one
				name->setCurrentIndex(row);
				QVERIFY(name->itemIcon(name->currentIndex()).isNull());
				row++;
			}
		}
		QCOMPARE(name->count(), row);
	}

	// A path typed relative to MPQDraft's own folder is passed on as a full
	// one, as the game is started in a folder of its own
	void aRelativeCustomPathIsMadeFull()
	{
		const QString exe = tempDir.filePath("Relative.exe");
		QFile file(exe);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.close();
		const QString current = QDir::currentPath();
		QVERIFY(QDir::setCurrent(tempDir.path()));

		TargetSelectionPage page;
		page.findChild<QTabWidget*>()->setCurrentIndex(TargetSelectionPage::CustomTab);
		child<QLineEdit>(page, "customTargetPathEdit")->setText("Relative.exe");
		PatchTarget target;
		QString problem;
		const bool chosen = page.currentTarget(target, problem);
		QDir::setCurrent(current);
		QVERIFY(chosen);
		QCOMPARE(QString::fromStdString(target.programPath), QDir::toNativeSeparators(exe));
	}

	// --- Patch wizard: what's patched ------------------------------------------

	void theTargetIsTheSelectedApplication()
	{
		const QString exe = QDir::toNativeSeparators(tempDir.filePath("Selected.exe"));
		QFile file(exe);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.close();
		AppSettings::RememberedApplication application;
		application.name = "Selected Game";
		application.executablePath = exe;
		application.parameters = "-window";
		application.shuntCount = 2;
		application.extendedRedir = false;
		application.noSpawning = true;
		AppSettings::rememberApplication(application);

		TargetSelectionPage page;
		page.findChild<QTabWidget*>()->setCurrentIndex(TargetSelectionPage::DetectedTab);
		select(child<QListWidget>(page, "gameList"), "Selected Game");
		PatchTarget target;
		QString problem;
		QVERIFY(page.currentTarget(target, problem));
		QCOMPARE(QString::fromStdString(target.programPath), exe);
		QCOMPARE(target.parameters, std::string("-window"));
		QCOMPARE(target.shuntCount, 2);
		QCOMPARE(target.flags, (uint32_t)MPQD_NO_SPAWNING);
	}

	void theTargetIsTheCustomTabs()
	{
		const QString exe = QDir::toNativeSeparators(tempDir.filePath("Custom.exe"));
		TargetSelectionPage page;
		page.findChild<QTabWidget*>()->setCurrentIndex(TargetSelectionPage::CustomTab);
		child<QLineEdit>(page, "customTargetPathEdit")->setText(exe);
		PatchOptionsWidget* options = child<PatchOptionsWidget>(page, "customOptions");
		options->setParameters("-fast");
		options->setShuntCount(1);
		options->setExtendedRedir(true);
		options->setNoSpawning(false);
		PatchTarget target;
		QString problem;
		QVERIFY(page.currentTarget(target, problem));
		QCOMPARE(QString::fromStdString(target.programPath), exe);
		QCOMPARE(target.parameters, std::string("-fast"));
		QCOMPARE(target.shuntCount, 1);
		QCOMPARE(target.flags, (uint32_t)MPQD_EXTENDED_REDIR);
	}

	void withNothingChosenThereIsNoTarget()
	{
		TargetSelectionPage page;
		PatchTarget target;
		QString problem;
		page.findChild<QTabWidget*>()->setCurrentIndex(TargetSelectionPage::DetectedTab);
		child<QListWidget>(page, "gameList")->setCurrentItem(nullptr);
		QVERIFY(!page.currentTarget(target, problem));
		QVERIFY(problem.isEmpty());
		page.findChild<QTabWidget*>()->setCurrentIndex(TargetSelectionPage::CustomTab);
		child<QLineEdit>(page, "customTargetPathEdit")->setText("  ");
		QVERIFY(!page.currentTarget(target, problem));
		QVERIFY(problem.isEmpty());
	}

	static QImage iconImage(const QIcon& icon)
	{
		return icon.pixmap(32, 32).toImage();
	}

	// Whether the color is that of the icon createProgramWithIcon gives a
	// program. Only Windows can show it; elsewhere Qt has one for any file.
	static bool isProgramsIcon(const QColor& color)
	{
#ifdef _WIN32
		return color == QColor(Qt::green);
#else
		return color.alpha() == 255 && color != QColor(Qt::red);
#endif
	}

	// A program whose icon is all green
	QString createProgramWithIcon(const QString& folder, const QString& name)
	{
		const QString path = QDir::toNativeSeparators(folder + "/" + name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test program");
		file.write(makeTestProgramWithIcon(0, 255, 0));
		return path;
	}

	// An application of the user's own is listed with the icon they gave it,
	// or else its program's
	void aRememberedApplicationIsListedWithItsProgramsIcon()
	{
		const QString folder = createFolder("listedicon");
		AppSettings::RememberedApplication own;
		own.name = "My Own Game";
		own.executablePath = createProgramWithIcon(folder, "Own.exe");
		AppSettings::rememberApplication(own);
		AppSettings::RememberedApplication overridden = own;
		overridden.name = "My Other Game";
		QImage image(32, 32, QImage::Format_RGB32);
		image.fill(Qt::red);
		overridden.iconPath = folder + "/Red.png";
		QVERIFY(image.save(overridden.iconPath));
		AppSettings::rememberApplication(overridden);

		TargetSelectionPage page;
		QListWidget* games = child<QListWidget>(page, "gameList");
		const QList<QListWidgetItem*> owns = games->findItems("My Own Game", Qt::MatchExactly);
		QCOMPARE(owns.size(), 1);
		QVERIFY(isProgramsIcon(iconImage(owns[0]->icon()).pixelColor(16, 16)));
		const QList<QListWidgetItem*> others = games->findItems("My Other Game", Qt::MatchExactly);
		QCOMPARE(others.size(), 1);
		QCOMPARE(iconImage(others[0]->icon()).pixelColor(16, 16), QColor(Qt::red));
	}

	// One without an icon, whose icon file is gone, or whose program has none,
	// is listed with a blank one, so the names stay in line
	void aRememberedApplicationWithoutAnIconIsListedWithABlankOne()
	{
		AppSettings::RememberedApplication withNone;
		withNone.name = "My Own Game";
		withNone.executablePath = createFileIn(createFolder("blankicon"), "Own.exe");
		AppSettings::rememberApplication(withNone);
		AppSettings::RememberedApplication withMissing;
		withMissing.name = "My Other Game";
		withMissing.executablePath = tempDir.filePath("Other.exe");
		withMissing.iconPath = tempDir.filePath("Gone.png");
		AppSettings::rememberApplication(withMissing);

		TargetSelectionPage page;
		QListWidget* games = child<QListWidget>(page, "gameList");
		for (const char* name : {"My Own Game", "My Other Game"})
		{
			const QList<QListWidgetItem*> items = games->findItems(name, Qt::MatchExactly);
			QCOMPARE(items.size(), 1);
			const QImage image = iconImage(items[0]->icon());
			QVERIFY2(!image.isNull(), name);
			for (int y = 0; y < image.height(); ++y)
				for (int x = 0; x < image.width(); ++x)
					QVERIFY2(image.pixelColor(x, y).alpha() == 0, name);
		}
		for (int i = 0; i < games->count(); ++i)
			QVERIFY2(!iconImage(games->item(i)->icon()).isNull(), qPrintable(games->item(i)->text()));
	}

	// The dialog shows the icon the user gives, or else a supported game's
	// own, or else the program's
	void rememberApplicationShowsTheProgramsIconUnlessAnotherIsGiven()
	{
		const QString folder = createFolder("previewicon");
		RememberApplicationDialog dialog(programAt(createProgramWithIcon(folder, "Game.exe")));
		QComboBox* name = child<QComboBox>(dialog, "appNameCombo");
		QLineEdit* icon = child<QLineEdit>(dialog, "appIconEdit");
		QLabel* preview = child<QLabel>(dialog, "appIconPreview");
		const auto shown = [preview]() { return preview->grab().toImage().pixelColor(preview->rect().center()); };

		name->setCurrentText("My Game");
		QVERIFY(isProgramsIcon(shown()));

		QImage image(64, 64, QImage::Format_RGB32);
		image.fill(Qt::red);
		const QString png = folder + "/icon.png";
		QVERIFY(image.save(png));
		icon->setText(png);
		QCOMPARE(shown(), QColor(Qt::red));
		icon->clear();
		QVERIFY(isProgramsIcon(shown()));

		// A supported game has its own, whatever its program's
		name->setCurrentText(name->itemText(0));
		QVERIFY(shown() != QColor(Qt::green));
		name->setCurrentText("My Game");
		QVERIFY(isProgramsIcon(shown()));

		// Without a program's, a blank one
		RememberApplicationDialog plain(programAt(createFileIn(folder, "Plain.exe")));
		child<QComboBox>(plain, "appNameCombo")->setCurrentText("My Game");
		QLabel* plainPreview = child<QLabel>(plain, "appIconPreview");
		QVERIFY(plainPreview->grab().toImage().pixelColor(plainPreview->rect().center()) != QColor(Qt::green));
	}
	// --- Patch wizard: the selected game's path -----------------------------

	void theSelectedGamesPathIsShownBelowTheList()
	{
		const QString exe = createFileIn(createFolder("shown"), "Shown.exe");
		AppSettings::RememberedApplication application;
		application.name = "Shown Game";
		application.executablePath = exe;
		AppSettings::rememberApplication(application);

		TargetSelectionPage page;
		page.findChild<QTabWidget*>()->setCurrentIndex(TargetSelectionPage::DetectedTab);
		PathLabel* label = child<PathLabel>(page, "gamePathLabel");
		QCOMPARE(label->path(), QString());
		select(child<QListWidget>(page, "gameList"), "Shown Game");
		QCOMPARE(label->path(), QDir::toNativeSeparators(exe));
	}

	// The path of the game that's patched, rather than of its launcher
	void aLaunchersGameIsThePathShown()
	{
		const QString folder = createFolder("launcher");
		const QString launcher = createFileIn(folder, "Diablo II.exe");
		const QString game = createFileIn(folder, "Game.exe");
		AppSettings::RememberedApplication application;
		application.name = "Launched Game";
		application.executablePath = launcher;
		AppSettings::rememberApplication(application);

		TargetSelectionPage page;
		page.findChild<QTabWidget*>()->setCurrentIndex(TargetSelectionPage::DetectedTab);
		select(child<QListWidget>(page, "gameList"), "Launched Game");
		QCOMPARE(child<PathLabel>(page, "gamePathLabel")->path(), QDir::toNativeSeparators(game));
	}

	// A path that doesn't fit is cut short, and is whole in the tooltip
	void aPathThatDoesntFitIsWholeInTheTooltip()
	{
		const QString path = "C:\\Games\\" + QString("Long Folder\\").repeated(10) + "Game.exe";
		PathLabel label;
		label.setPath(path);
		label.show();
		label.resize(2000, label.sizeHint().height());
		QCOMPARE(label.text(), path);
		QCOMPARE(label.toolTip(), QString());

		label.resize(100, label.sizeHint().height());
		QVERIFY(label.text() != path);
		QVERIFY(label.fontMetrics().horizontalAdvance(label.text()) <= label.contentsRect().width());
		QCOMPARE(label.toolTip(), path);
		QCOMPARE(label.path(), path);
	}

	void aPathCanBeCopiedFromItsMenu()
	{
		PathLabel label;
		label.setPath("C:\\Games\\Game.exe");
		QApplication::clipboard()->clear();
		std::unique_ptr<QMenu> menu(label.createContextMenu());
		QCOMPARE(menu->actions().size(), 1);
		QCOMPARE(menu->actions()[0]->text(), QString("Copy path"));
		menu->actions()[0]->trigger();
		QCOMPARE(QApplication::clipboard()->text(), QString("C:\\Games\\Game.exe"));
	}

	// Nothing to copy without a path
	void noPathHasNoMenu()
	{
		PathLabel label;
		QVERIFY(!label.createContextMenu());
	}

	// Removing the selected application leaves nothing selected, so Next is
	// disabled, rather than leading to a launch without a program
	void removingTheSelectedApplicationLeavesThePageIncomplete()
	{
		const QString exe = tempDir.filePath("Removed.exe");
		QFile file(exe);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.close();
		AppSettings::RememberedApplication application;
		application.name = "Removed Game";
		application.executablePath = exe;
		AppSettings::rememberApplication(application);

		TargetSelectionPage page;
		QListWidget* games = child<QListWidget>(page, "gameList");
		select(games, "Removed Game");
		QVERIFY(page.isComplete());

		QSignalSpy changed(&page, &QWizardPage::completeChanged);
		page.forgetApplication("Removed Game");
		QVERIFY(games->findItems("Removed Game", Qt::MatchExactly).isEmpty());
		QVERIFY(!page.isComplete());
		QVERIFY(changed.count() > 0);
	}

	// --- The options a program is started with ------------------------------

	void patchOptionsStartFromTheDefaults()
	{
		PatchOptionsWidget options;
		QCOMPARE(options.parameters(), QString());
		QCOMPARE(options.shuntCount(), 0);
		QVERIFY(!options.noSpawning());
		QCOMPARE(options.extendedRedir(), defaultExtendedRedir(nullptr));
	}

	void patchOptionsKeepWhatTheyAreGiven()
	{
		PatchOptionsWidget options;
		options.setParameters("-window");
		options.setShuntCount(2);
		options.setNoSpawning(true);
		options.setExtendedRedir(!defaultExtendedRedir(nullptr));
		QCOMPARE(options.parameters(), QString("-window"));
		QCOMPARE(options.shuntCount(), 2);
		QVERIFY(options.noSpawning());
		QCOMPARE(options.extendedRedir(), !defaultExtendedRedir(nullptr));
	}

	// Each change the user makes is told, so the page can save it, and none while its signals are blocked
	void patchOptionsSayWhenTheyChange()
	{
		PatchOptionsWidget options;
		QSignalSpy changed(&options, &PatchOptionsWidget::changed);
		QSignalSpy redirection(&options, &PatchOptionsWidget::extendedRedirToggled);
		child<QLineEdit>(options, "parametersEdit")->setText("-x");
		child<QSpinBox>(options, "shuntCountSpinBox")->setValue(1);
		child<QCheckBox>(options, "noSpawningCheckbox")->setChecked(true);
		child<QCheckBox>(options, "extendedRedirCheckbox")->toggle();
		QCOMPARE(changed.count(), 4);
		QCOMPARE(redirection.count(), 1);

		const QSignalBlocker blocker(options);
		options.setShuntCount(5);
		options.setExtendedRedir(!options.extendedRedir());
		QCOMPARE(changed.count(), 4);
		QCOMPARE(redirection.count(), 1);
	}

	// What a game has, beside each, for the custom registry
	void patchOptionsCanShowAGamesValues()
	{
		PatchOptionsWidget options;
		QLabel* shuntCount = child<QLabel>(options, "shuntCountReference");
		QVERIFY(shuntCount->text().isEmpty());

		options.showReference("Diablo", 1, false, true);
		QCOMPARE(shuntCount->text(), QString("Diablo: 1"));
		QCOMPARE(child<QLabel>(options, "noSpawningReference")->text(), QString("Diablo: No"));
		QCOMPARE(child<QLabel>(options, "extendedRedirReference")->text(), QString("Diablo: Yes"));
	}

	// The first of them gets the focus given to the whole
	void patchOptionsGiveTheirFocusToTheParameters()
	{
		PatchOptionsWidget options;
		QCOMPARE(options.focusProxy(), static_cast<QWidget*>(child<QLineEdit>(options, "parametersEdit")));
	}

	// --- SEMPQ wizard: custom registry shunt count ---------------------------

	void customRegistryShuntCountFollowsTheSelectedGame()
	{
		SEMPQTargetPage page;
		QListWidget* games = child<QListWidget>(page, "gameList");
		PatchOptionsWidget* options = child<PatchOptionsWidget>(page, "customRegOptions");

		select(games, gameWithShuntCount(1));
		QCOMPARE(options->shuntCount(), 1);

		select(games, gameWithShuntCount(0));
		QCOMPARE(options->shuntCount(), 0);
	}

	void savedCustomRegistryShuntCountIsKept()
	{
		AppSettings::SEMPQTargetPage saved;
		saved.selectedGame = gameWithShuntCount(0);
		saved.customRegShuntCount = 3;
		AppSettings::setSEMPQTargetPage(saved);

		SEMPQTargetPage page;
		page.initializePage();
		QCOMPARE(child<PatchOptionsWidget>(page, "customRegOptions")->shuntCount(), 3);
	}

	// With the program's full path in the registry, the file names are disabled,
	// and aren't used, so they mustn't decide anything either
	void fileNamesArentGivenWhenTheRegistryHasTheFullPath()
	{
		SEMPQTargetPage page;
		page.findChild<QTabWidget*>()->setCurrentIndex(SEMPQTargetPage::CustomRegistryTab);
		child<QLineEdit>(page, "customRegExeEdit")->setText("StarCraft.exe");
		child<QLineEdit>(page, "customRegTargetFileEdit")->setText("StarCraft.exe");
		child<QCheckBox>(page, "customRegIsFullPathCheckbox")->setChecked(true);
		const SEMPQTargetSettings settings = page.getTargetSettings();
		QVERIFY(settings.valueIsFullPath);
		QCOMPARE(settings.spawnFileName, std::string());
		QCOMPARE(settings.targetFileName, std::string());
	}

	// Loading the page used to store the selected game's defaults in place of these three
	void loadingTheTargetPageKeepsWhatWasSaved()
	{
		// Hellfire: a shunt count of 1, and extended redirection
		const QString game = gameWithShuntCount(1);
		const bool gameDefault = true;
		AppSettings::SEMPQTargetPage saved;
		saved.selectedGame = game;
		saved.customRegShuntCount = 2;
		saved.customRegExtendedRedir = !gameDefault;
		saved.customTargetExtendedRedir = true;
		AppSettings::setSEMPQTargetPage(saved);

		for (int load = 0; load < 2; ++load)
		{
			SEMPQTargetPage page;
			page.initializePage();
			QCOMPARE(child<PatchOptionsWidget>(page, "customRegOptions")->shuntCount(), 2);

			QSettings stored;
			QCOMPARE(stored.value("SEMPQWizard/Target/customRegShuntCount").toInt(), 2);
			QCOMPARE(stored.value("SEMPQWizard/Target/customRegExtendedRedir").toBool(), !gameDefault);
			QCOMPARE(stored.value("SEMPQWizard/Target/customTargetExtendedRedir").toBool(), true);
		}
	}

	// --- SEMPQ wizard: progress -----------------------------------------------

	// It's told what it shows, rather than looking for the other pages
	void theProgressPageShowsWhatItsGiven()
	{
		QWizard wizard;
		SEMPQProgressPage* page = new SEMPQProgressPage(&wizard);
		page->setSummary([]() {
			SEMPQSummary summary;
			summary.pluginNames = QStringList({"Shown.qdp"});
			summary.hasMPQ = false;
			summary.outputPath = "C:\\Out\\Mod.exe";
			return summary;
		});
		page->setParamsBuilder([](SEMPQCreationParams&, QString& error) {
			error = "Not now";
			return false;
		});
		wizard.addPage(page);
		wizard.restart();

		const QString status = child<QLabel>(*page, "statusLabel")->text();
		QVERIFY2(status.contains("C:\\Out\\Mod.exe"), qPrintable(status));
		const QString log = child<QTextEdit>(*page, "progressLog")->toPlainText();
		QVERIFY2(log.contains("Shown.qdp"), qPrintable(log));
		QVERIFY2(log.contains("No MPQ"), qPrintable(log));
	}

	// --- SEMPQ wizard: name ----------------------------------------------------

	// The SEMPQ creator only takes .ico files, and used to refuse anything else only at the end
	void theSEMPQWizardOnlyTakesAnIconFile()
	{
		SEMPQSettingsPage page;
		child<QLineEdit>(page, "sempqNameEdit")->setText("Mod");
		child<QLineEdit>(page, "outputPathEdit")->setText(QDir::toNativeSeparators(tempDir.filePath("Mod.exe")));
		QVERIFY(page.isComplete());

		QLineEdit* icon = child<QLineEdit>(page, "iconPathEdit");
		const QString png = QDir::toNativeSeparators(tempDir.filePath("icon.png"));
		QImage image(16, 16, QImage::Format_ARGB32);
		image.fill(Qt::red);
		QVERIFY(image.save(png, "PNG"));
		QSignalSpy completeChanged(&page, &QWizardPage::completeChanged);
		icon->setText(png);
		QVERIFY(!page.isComplete());
		QVERIFY(!icon->styleSheet().isEmpty());
		QVERIFY(completeChanged.count() >= 1);

		// An icon with one image, of 40 bytes, just after its header
		QByteArray ico;
		const char header[] = {0, 0, 1, 0, 1, 0, 16, 16, 0, 0, 1, 0, 32, 0, 40, 0, 0, 0, 22, 0, 0, 0};
		ico.append(header, sizeof(header));
		ico.append(40, '\0');
		const QString icoPath = QDir::toNativeSeparators(tempDir.filePath("icon.ico"));
		QFile file(icoPath);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(ico);
		file.close();
		icon->setText(icoPath);
		QVERIFY(page.isComplete());
		QVERIFY(icon->styleSheet().isEmpty());
	}

	// A path of only spaces is nothing, once it's trimmed
	void aCustomTargetOfOnlySpacesIsNotEnough()
	{
		SEMPQTargetPage page;
		child<QTabWidget>(page, "tabWidget")->setCurrentIndex(SEMPQTargetPage::CustomTargetTab);
		child<QLineEdit>(page, "customPathEdit")->setText("   ");
		QVERIFY(!page.isComplete());
	}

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
		if (lengthInCodePage("\xea\xb0\x80", 949) != 2)  // A Korean letter
			QSKIP("Only Windows has the tables for code page 949");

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

	void droppedFoldersAreFound()
	{
		const QString folder = createFolder("dropped folder");
		const DroppedFiles files = findDroppedFiles({QDir::fromNativeSeparators(folder) + "/"});
		QCOMPARE(files.folders, QStringList({folder}));
		QVERIFY(!files.isEmpty());
	}

	void droppedFilesWithNonAsciiNamesAreKept()
	{
		const QString mpq = createFile(QString::fromWCharArray(L"\u00e5\u65e5.mpq"));
		QCOMPARE(findDroppedFiles({mpq}).mpqs, QStringList({mpq}));
	}

	// MPQDraft gives Qt its arguments in UTF-8, which Qt reads as the system code page
	// once they aren't ASCII. They're read from argv as UTF-8 instead.
	void droppedFilesWithNonAsciiNamesAreReadFromUtf8Arguments()
	{
		const QString mpq = createFile(QString::fromWCharArray(L"Bl\u00e5\u65e5.mpq"));
		QByteArray program("MPQDraft.exe"), file(mpq.toUtf8());
		char* argv[] = {program.data(), file.data(), nullptr};
		QCOMPARE(utf8Arguments(2, argv), QStringList({mpq}));
		QCOMPARE(findDroppedFiles(utf8Arguments(2, argv)).mpqs, QStringList({mpq}));
	}

	void droppedMPQsAreAddedTicked()
	{
		const QString remembered = createFile("remembered.mpq");
		const QString dropped = createFile("dropped.mpq");
		const QString droppedAgain = createFile("listed.mpq");

		seedMPQs({{remembered, true}, {droppedAgain, false}});

		QWizard wizard;
		wizard.setWindowTitle("MPQDraft Patch Wizard");
		MPQSelectionPage* page = new MPQSelectionPage;
		wizard.addPage(page);
		page->setFilesToAdd({dropped, droppedAgain});
		wizard.restart();

		QTreeWidget* list = mpqList(page);
		QCOMPARE(list->topLevelItemCount(), 3);
		QCOMPARE(list->topLevelItem(2)->text(0), dropped);
		QCOMPARE(checkedItems(list), QStringList({remembered, droppedAgain, dropped}));

		// Remembered for next time, as with the Add button
		QCOMPARE(QSettings().value("PatchWizard/MPQ/mpqs/2/path").toString(), dropped);
	}

	void droppedPluginsAreAddedTicked()
	{
		const QString plugin = createPlugin("dropped.qdp");

		QWizard wizard;
		wizard.setWindowTitle("MPQDraft Patch Wizard");
		PluginPage* page = new PluginPage(PluginPage::Mode::Patch);
		wizard.addPage(page);
		page->setFilesToAdd({plugin});
		wizard.restart();

		QListWidget* list = child<QListWidget>(*page, "pluginListWidget");
		QCOMPARE(list->count(), 1);
		QCOMPARE(list->item(0)->data(Qt::UserRole).toString(), plugin);
		QCOMPARE(list->item(0)->checkState(), Qt::Checked);
		QCOMPARE(page->selection().tickedPaths().size(), (size_t)1);
	}

	void patchWizardPassesDroppedFilesToItsPages()
	{
		DroppedFiles files;
		files.mpqs << createFile("wizard.mpq");
		files.plugins << createPlugin("wizard.qdp");
		const QString folder = createFolder("wizard");
		const QString inFolder = createFileIn(folder, "a.mpq");
		files.folders << folder;

		PatchWizard wizard;
		wizard.addDroppedFiles(files);

		MPQSelectionPage* mpqPage = wizard.findChild<MPQSelectionPage*>();
		PluginPage* pluginPage = wizard.findChild<PluginPage*>();
		QVERIFY(mpqPage && pluginPage);
		mpqPage->initializePage();
		pluginPage->initializePage();

		QCOMPARE(mpqPage->getSelectedMPQs(), files.mpqs);
		QTreeWidget* list = mpqList(mpqPage);
		QCOMPARE(list->topLevelItemCount(), 2);
		QCOMPARE(list->topLevelItem(1)->text(0), folder);
		QCOMPARE(list->topLevelItem(1)->child(0)->data(0, Qt::UserRole).toString(), inFolder);
		QCOMPARE(pluginPage->selection().tickedPaths(), std::vector<std::string>({files.plugins[0].toStdString()}));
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
		QTreeWidget* list = mpqList(page);
		list->topLevelItem(0)->setCheckState(0, Qt::Unchecked);
		wizard.restart();
		QCOMPARE(list->topLevelItem(0)->checkState(0), Qt::Unchecked);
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

		seedMPQs({{listed, false}});

		QWizard wizard;
		wizard.setWindowTitle("MPQDraft Patch Wizard");
		MPQSelectionPage* page = new MPQSelectionPage;
		wizard.addPage(page);
		wizard.restart();

		QTreeWidget* list = mpqList(page);
		QCOMPARE(checkedItems(list), QStringList());

		page->addMPQs({forwardSlashes ? QDir::fromNativeSeparators(listed) : listed});
		QCOMPARE(list->topLevelItemCount(), 1);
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

		seedPlugins(AppSettings::Wizard::Patch, {{plugin, false}});

		QWizard wizard;
		wizard.setWindowTitle("MPQDraft Patch Wizard");
		PluginPage* page = new PluginPage(PluginPage::Mode::Patch);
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

	// --- Folders in the MPQ list ---------------------------------------------

	void addedFolderListsItsMPQsUnticked()
	{
		const QString folder = createFolder("listed");
		const QString b = createFileIn(folder, "b.mpq");
		const QString a = createFileIn(folder, "A.d2m");
		createFileIn(folder, "readme.txt");
		createFileIn(createFolder("listed/sub"), "deeper.mpq");

		QWizard wizard;
		MPQSelectionPage* page = showMPQPage(wizard);
		page->addFolder(QDir::fromNativeSeparators(folder));
		page->addFolder(folder);  // Listed once

		QTreeWidget* list = mpqList(page);
		QCOMPARE(list->topLevelItemCount(), 1);
		QTreeWidgetItem* entry = list->topLevelItem(0);
		QCOMPARE(entry->text(0), folder);
		QCOMPARE(namesIn(entry), QStringList({"A.d2m", "b.mpq"}));
		QCOMPARE(entry->checkState(0), Qt::Unchecked);
		QCOMPARE(page->getSelectedMPQs(), QStringList());

		// Ticking the folder ticks its MPQs
		entry->setCheckState(0, Qt::Checked);
		QCOMPARE(page->getSelectedMPQs(), QStringList({a, b}));
		entry->child(1)->setCheckState(0, Qt::Unchecked);
		QCOMPARE(entry->checkState(0), Qt::PartiallyChecked);
		QCOMPARE(page->getSelectedMPQs(), QStringList({a}));
	}

	void folderChangesArePickedUpNextTime()
	{
		const QString folder = createFolder("changing");
		const QString a = createFileIn(folder, "a.mpq");
		const QString b = createFileIn(folder, "b.mpq");
		const QString c = createFileIn(folder, "c.mpq");
		const QString before = createFile("before.mpq");

		{
			QWizard wizard;
			MPQSelectionPage* page = showMPQPage(wizard);
			page->addMPQs({before});
			page->addFolder(folder);
			QTreeWidgetItem* entry = mpqList(page)->topLevelItem(1);
			entry->child(2)->setCheckState(0, Qt::Checked);

			// c goes first in the folder
			selectOnly(mpqList(page), entry->child(2));
			click(page, "moveMPQUpButton");
			click(page, "moveMPQUpButton");
			QCOMPARE(namesIn(entry), QStringList({"c.mpq", "a.mpq", "b.mpq"}));
		}

		QVERIFY(QFile::remove(a));
		const QString z = createFileIn(folder, "z.mpq");
		const QString d = createFileIn(folder, "d.mpq");

		QWizard wizard;
		MPQSelectionPage* page = showMPQPage(wizard);
		QTreeWidget* list = mpqList(page);
		QCOMPARE(list->topLevelItemCount(), 2);
		QTreeWidgetItem* entry = list->topLevelItem(1);
		QCOMPARE(entry->text(0), folder);
		// New ones go last, by name, unticked
		QCOMPARE(namesIn(entry), QStringList({"c.mpq", "b.mpq", "d.mpq", "z.mpq"}));
		QCOMPARE(page->getSelectedMPQs(), QStringList({before, c}));
	}

	void missingFolderStaysListed()
	{
		const QString folder = createFolder("vanishing");
		createFileIn(folder, "a.mpq");
		{
			QWizard wizard;
			showMPQPage(wizard)->addFolder(folder);
		}
		QVERIFY(QDir(folder).removeRecursively());

		QWizard wizard;
		MPQSelectionPage* page = showMPQPage(wizard);
		QTreeWidget* list = mpqList(page);
		QCOMPARE(list->topLevelItemCount(), 1);
		QCOMPARE(list->topLevelItem(0)->text(0), folder);
		QCOMPARE(list->topLevelItem(0)->childCount(), 0);
		QCOMPARE(list->topLevelItem(0)->foreground(0).color(), QColor(Qt::red));
	}

	void mpqMovedOutOfItsFolderIsDuplicated()
	{
		const QString folder = createFolder("moving");
		const QString a = createFileIn(folder, "a.mpq");
		const QString b = createFileIn(folder, "b.mpq");
		const QString other = createFile("other.mpq");

		QWizard wizard;
		MPQSelectionPage* page = showMPQPage(wizard);
		QTreeWidget* list = mpqList(page);
		page->addFolder(folder);
		page->addMPQs({other});
		QTreeWidgetItem* entry = list->topLevelItem(0);
		entry->setCheckState(0, Qt::Checked);

		// Up from the top of the folder puts a copy above it
		selectOnly(list, entry->child(0));
		click(page, "moveMPQUpButton");
		QCOMPARE(list->topLevelItemCount(), 3);
		QCOMPARE(list->topLevelItem(0)->text(0), a);
		QCOMPARE(list->topLevelItem(0)->checkState(0), Qt::Checked);
		QVERIFY(list->topLevelItem(0)->isSelected());
		QCOMPARE(namesIn(entry), QStringList({"a.mpq", "b.mpq"}));

		// Down from the bottom puts a copy below it
		selectOnly(list, entry->child(1));
		click(page, "moveMPQDownButton");
		QCOMPARE(list->topLevelItemCount(), 4);
		QCOMPARE(list->topLevelItem(2)->text(0), b);
		QCOMPARE(namesIn(entry), QStringList({"a.mpq", "b.mpq"}));

		// Each MPQ is loaded once, where its own entry is
		QCOMPARE(page->getSelectedMPQs(), QStringList({a, b, other}));

		// The copies are ticked together, both ways
		list->topLevelItem(0)->setCheckState(0, Qt::Unchecked);
		QCOMPARE(entry->child(0)->checkState(0), Qt::Unchecked);
		entry->child(1)->setCheckState(0, Qt::Unchecked);
		QCOMPARE(list->topLevelItem(2)->checkState(0), Qt::Unchecked);
		QCOMPARE(page->getSelectedMPQs(), QStringList({other}));
		page->addMPQs({a});
		QCOMPARE(list->topLevelItemCount(), 4);
		QCOMPARE(entry->child(0)->checkState(0), Qt::Checked);

		// Moving it out again moves the copy
		selectOnly(list, entry->child(0));
		click(page, "moveMPQUpButton");
		QCOMPARE(list->topLevelItemCount(), 4);
		QCOMPARE(list->topLevelItem(0)->text(0), a);
	}

	void mpqAddedFromAListedFolderIsDuplicated()
	{
		const QString folder = createFolder("adding");
		const QString a = createFileIn(folder, "a.mpq");

		QWizard wizard;
		MPQSelectionPage* page = showMPQPage(wizard);
		QTreeWidget* list = mpqList(page);
		page->addFolder(folder);
		page->addMPQs({QDir::fromNativeSeparators(a)});
		QCOMPARE(list->topLevelItemCount(), 2);
		QCOMPARE(list->topLevelItem(0)->child(0)->checkState(0), Qt::Checked);
		QCOMPARE(page->getSelectedMPQs(), QStringList({a}));
	}

	void copiesAreRemembered()
	{
		const QString folder = createFolder("remembering");
		const QString a = createFileIn(folder, "a.mpq");
		const QString b = createFileIn(folder, "b.mpq");
		{
			QWizard wizard;
			MPQSelectionPage* page = showMPQPage(wizard);
			page->addFolder(folder);
			QTreeWidgetItem* entry = mpqList(page)->topLevelItem(0);
			entry->child(1)->setCheckState(0, Qt::Checked);
			selectOnly(mpqList(page), entry->child(1));
			click(page, "moveMPQDownButton");
		}

		QWizard wizard;
		MPQSelectionPage* page = showMPQPage(wizard);
		QTreeWidget* list = mpqList(page);
		QCOMPARE(list->topLevelItemCount(), 2);
		QCOMPARE(namesIn(list->topLevelItem(0)), QStringList({"a.mpq", "b.mpq"}));
		QCOMPARE(list->topLevelItem(1)->text(0), b);
		QCOMPARE(page->getSelectedMPQs(), QStringList({b}));
	}

	void mpqsInAFolderCanOnlyBeRemovedWithIt()
	{
		const QString folder = createFolder("removing");
		const QString a = createFileIn(folder, "a.mpq");

		QWizard wizard;
		MPQSelectionPage* page = showMPQPage(wizard);
		QTreeWidget* list = mpqList(page);
		page->addFolder(folder);
		page->addMPQs({a});

		QPushButton* remove = child<QPushButton>(*page, "removeMPQButton");
		selectOnly(list, list->topLevelItem(0)->child(0));
		QVERIFY(!remove->isEnabled());

		// The folder goes with its MPQs, but the copy stays
		selectOnly(list, list->topLevelItem(0));
		click(page, "removeMPQButton");
		QCOMPARE(list->topLevelItemCount(), 1);
		QCOMPARE(list->topLevelItem(0)->text(0), a);
		QCOMPARE(page->getSelectedMPQs(), QStringList({a}));
	}

	void foldersMoveAsAWhole()
	{
		const QString folder = createFolder("whole");
		createFileIn(folder, "a.mpq");
		const QString other = createFile("whole.mpq");

		QWizard wizard;
		MPQSelectionPage* page = showMPQPage(wizard);
		QTreeWidget* list = mpqList(page);
		page->addMPQs({other});
		page->addFolder(folder);

		selectOnly(list, list->topLevelItem(1));
		click(page, "moveMPQUpButton");
		QCOMPARE(list->topLevelItem(0)->text(0), folder);
		QCOMPARE(namesIn(list->topLevelItem(0)), QStringList({"a.mpq"}));
		QCOMPARE(list->topLevelItem(1)->text(0), other);
	}

	// Images and icons are sized in pixels, so on a high-DPI screen they have to be
	// scaled up along with the text. Odd factors such as 250% are kept as they are.
	void scalesWithTheScreen()
	{
		enableHighDpiScaling();
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
		QVERIFY(QCoreApplication::testAttribute(Qt::AA_EnableHighDpiScaling));
		QVERIFY(QCoreApplication::testAttribute(Qt::AA_UseHighDpiPixmaps));
#endif
		QCOMPARE(QGuiApplication::highDpiScaleFactorRoundingPolicy(),
		         Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
	}

	// After a drop that ends as a move, the view deletes what's selected
	// Wide screens have more room across than down, so the wizards are wide
	void theWizardsOpenWiderThanTall()
	{
		PatchWizard patchWizard;
		patchWizard.show();
		QVERIFY(patchWizard.width() >= patchWizard.height() * 3 / 2);

		SEMPQWizard sempqWizard;
		sempqWizard.show();
		QVERIFY(sempqWizard.width() >= sempqWizard.height() * 3 / 2);
	}

	void theWizardsOpenEquallyTall()
	{
		PatchWizard patchWizard;
		patchWizard.show();
		SEMPQWizard sempqWizard;
		sempqWizard.show();
		QCOMPARE(sempqWizard.height(), patchWizard.height());
	}

	// Each option's "?" explains it in its tooltip
	void helpLabelExplainsInItsTooltip()
	{
		QWidget parent;
		QLabel* help = createHelpLabel("<b>Explained</b>", &parent);
		QCOMPARE(help->parentWidget(), &parent);
		QCOMPARE(help->text(), QString(" ? "));
		QCOMPARE(help->toolTip(), QString("<b>Explained</b>"));
		QCOMPARE(help->cursor().shape(), Qt::WhatsThisCursor);
		QVERIFY(help->styleSheet().contains("#0079ff"));
	}

	// A field that's wrong is red, and says why in its tooltip, until it's right
	void aFieldIsMarkedWithItsProblem()
	{
		QLineEdit field;
		markField(&field, "Broken");
		QCOMPARE(field.toolTip(), QString("Broken"));
		QVERIFY(field.styleSheet().contains("#ff6b6b"));

		markField(&field, QString());
		QCOMPARE(field.toolTip(), QString());
		QCOMPARE(field.styleSheet(), QString());
	}

	void aPathIsCheckedToBeAFile()
	{
		const QString folder = createFolder("checked");
		QCOMPARE(fileProblem(createFileIn(folder, "a.mpq")), QString());
		QCOMPARE(fileProblem(folder), QString("Path is not a file"));
		QCOMPARE(fileProblem(folder + "/missing.mpq"), QString("File does not exist"));
	}

	// On Windows, this test has only the Qt image plugins MPQDraft has. JPEGs and
	// GIFs used to be offered, which MPQDraft can't read.
	void everyImageOfferedAsAnIconCanBeRead()
	{
		const QString images = iconFilesFilter().section(";;", 0, 0);
		QRegularExpressionMatchIterator types = QRegularExpression("\\*\\.(\\w+)").globalMatch(images);
		QVERIFY(types.hasNext());
		while (types.hasNext())
		{
			const QString type = types.next().captured(1);
			QVERIFY2(QImageReader::supportedImageFormats().contains(type.toLatin1()), qPrintable(type));
		}
	}

	// The sidebar's image sits in a grey frame, with room around it
	void sidebarFramesItsImage()
	{
		QPixmap image(4, 3);
		image.fill(Qt::red);
		const QImage sidebar = framedSidebarPixmap(image, 7).toImage();

		// 25 at the sides and 7 above and below, a frame of 1, and 10 inside it
		QCOMPARE(sidebar.size(), QSize(4 + 2 * (25 + 1 + 10), 3 + 2 * (7 + 1 + 10)));
		QCOMPARE(sidebar.pixelColor(0, 0).alpha(), 0);
		QCOMPARE(sidebar.pixelColor(25, 7), QColor(100, 100, 100));
		QCOMPARE(sidebar.pixelColor(26, 8), QColor(200, 200, 200));
		QCOMPARE(sidebar.pixelColor(36, 18), QColor(Qt::red));
		QCOMPARE(sidebar.pixelColor(39, 20), QColor(Qt::red));
		QCOMPARE(sidebar.pixelColor(40, 21), QColor(200, 200, 200));
	}

	// The patch wizard has less room above and below its sidebar, which keeps it low
	void wizardsFrameTheirSidebars()
	{
		const QSize image = QPixmap(":/images/wizard.png").size();
		QVERIFY(!image.isEmpty());
		PatchWizard patch;
		QCOMPARE(patch.pixmap(QWizard::WatermarkPixmap).size(), image + QSize(72, 42));
		SEMPQWizard sempq;
		QCOMPARE(sempq.pixmap(QWizard::WatermarkPixmap).size(), image + QSize(72, 72));
	}

	void droppedEntriesStayListed()
	{
		const QString folder = createFolder("dragging");
		const QString a = createFileIn(folder, "a.mpq");
		const QString other = createFile("dragging.mpq");

		QWizard wizard;
		MPQSelectionPage* page = showMPQPage(wizard);
		QTreeWidget* list = mpqList(page);
		page->addMPQs({other});
		page->addFolder(folder);

		// An MPQ dragged out of its folder, to the end of the list
		selectOnly(list, list->topLevelItem(1)->child(0));
		QMimeData* data = list->model()->mimeData(list->selectionModel()->selectedIndexes());
		// Sent straight to the list, as only a drag that starts in it is let in
		QDropEvent drop(QPointF(5, 5000), Qt::MoveAction, data, Qt::LeftButton, Qt::NoModifier);
		static_cast<MPQTreeWidget*>(list)->dropEvent(&drop);
		delete data;

		QVERIFY(drop.isAccepted());
		QVERIFY(drop.dropAction() != Qt::MoveAction);
		QCOMPARE(list->topLevelItemCount(), 3);
		QCOMPARE(list->topLevelItem(2)->text(0), a);
		QVERIFY(list->topLevelItem(2)->isSelected());
		QCOMPARE(namesIn(list->topLevelItem(1)), QStringList({"a.mpq"}));
	}
};

QTEST_MAIN(GuiTests)
#include "tst_gui.moc"
