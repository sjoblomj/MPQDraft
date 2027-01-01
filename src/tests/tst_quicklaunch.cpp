/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_quicklaunch.cpp : The patch wizard's quick launches: the first page's
// section that lists them, the dialog that saves one, and the last page's
// button. Launching one is tested with a game, in tst_patchwizard.cpp.

#include <QtTest>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTimer>
#include "app/gui/helpers/highdpi.h"
#include "app/gui/helpers/quicklaunchicon.h"
#include "app/gui/helpers/quicklaunchwidget.h"
#include "app/gui/patchwizard.h"
#include "app/gui/quicklaunchdialog.h"
#include "tests/testsettings.h"

class QuickLaunchTests : public QObject
{
	Q_OBJECT

public:
	// Run the wizard as MPQDraft does, scaled to the screen
	static void initMain() { enableHighDpiScaling(); }

private:
	QScopedPointer<QTemporaryDir> dir;

	QString createFile(const QString& name) const
	{
		const QString path = QDir::toNativeSeparators(dir->filePath(name));
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly) || file.write("x") != 1)
			qFatal("Could not create a test file");
		return path;
	}

	QString createImage(const QString& name, const QColor& color) const
	{
		QImage image(32, 32, QImage::Format_ARGB32);
		image.fill(color);
		const QString path = QDir::toNativeSeparators(dir->filePath(name));
		if (!image.save(path))
			qFatal("Could not create a test image");
		return path;
	}

	AppSettings::QuickLaunch launchOf(const QString& name) const
	{
		AppSettings::QuickLaunch launch;
		launch.name = name;
		launch.program.name = "Game of " + name;
		launch.program.executablePath = createFile(name + ".exe");
		launch.mpqs << createFile(name + "1.mpq") << createFile(name + "2.mpq");
		AppSettings::PluginEntry plugin;
		plugin.path = createFile(name + ".qdp");
		launch.plugins << plugin;
		return launch;
	}

	static QColor colorOf(const AppSettings::QuickLaunch& launch)
	{
		return quickLaunchIcon(launch).pixmap(32, 32).toImage().pixelColor(16, 16);
	}

	// Answers the next message box
	void answer(QMessageBox::StandardButton button)
	{
		QTimer::singleShot(0, this, [button]() {
			if (QMessageBox* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
				box->button(button)->click();
		});
	}

private slots:
	void initTestCase()
	{
		QCoreApplication::setOrganizationName("MPQDraft Tests");
		QCoreApplication::setApplicationName("QuickLaunchTests");
	}

	void init()
	{
		AppSettings::clear();
		dir.reset(new QTemporaryDir());
		QVERIFY(dir->isValid());
	}

	void cleanup()
	{
		AppSettings::clear();
	}

	// The group box and all
	void withoutQuickLaunchesTheSectionIsHidden()
	{
		PatchWizard wizard;
		QuickLaunchWidget* section = wizard.findChild<QuickLaunchWidget*>();
		QVERIFY(section);
		QVERIFY(section->isHidden());

		AppSettings::saveQuickLaunch(launchOf("mod"));
		section->reload();
		QVERIFY(!section->isHidden());
	}

	// As the tabs are, also behind the summary, which has a background of its own
	void theGroupBoxIsWhiteInside()
	{
		AppSettings::saveQuickLaunch(launchOf("mod"));
#ifndef _WIN32
		// The usual style elsewhere, Fusion, tints the inside of every group box
		const QScopedPointer<QStyle> style(QStyleFactory::create("Windows"));
		QVERIFY(style);
#endif
		QuickLaunchWidget widget;
#ifndef _WIN32
		widget.setStyle(style.data());
#endif
		widget.setAttribute(Qt::WA_DontShowOnScreen);
		widget.resize(500, widget.sizeHint().height());
		widget.show();
		QCoreApplication::processEvents();
		const QImage image = widget.grab().toImage();
		const qreal scale = image.devicePixelRatio();
		const QWidget* summary = widget.findChild<QLabel*>("quickLaunchSummary");
		const QPoint inSummary = summary->mapTo(&widget, summary->rect().bottomRight() - QPoint(3, 3));
		const QPoint inMargin(widget.width() / 2, widget.height() - 5);
		for (const QPoint& point : {inSummary, inMargin})
			QCOMPARE(image.pixelColor((QPointF(point) * scale).toPoint()), widget.palette().color(QPalette::Base));
	}

	// With what it's for at the top, also when the wizard is at its smallest
	void theGroupBoxSaysWhatItIsForAndFitsOnThePage()
	{
		AppSettings::saveQuickLaunch(launchOf("mod"));
		PatchWizard wizard;
		wizard.setAttribute(Qt::WA_DontShowOnScreen);
		wizard.show();
		wizard.resize(wizard.minimumSize());
		QCoreApplication::processEvents();
		const QuickLaunchWidget* section = wizard.findChild<QuickLaunchWidget*>();
		const QLabel* explanation = section->findChild<QLabel*>("quickLaunchExplanation");
		QVERIFY(explanation);
		QVERIFY(explanation->text().contains("mod"));
		QVERIFY(explanation->height() >= explanation->heightForWidth(explanation->width()));
		QVERIFY(explanation->geometry().bottom() < section->findChild<QComboBox*>("quickLaunchCombo")->geometry().top());
		QVERIFY(section->geometry().bottom() <= wizard.currentPage()->rect().bottom());
	}

	void theSelectedLaunchIsListedAndLaunched()
	{
		const AppSettings::QuickLaunch first = launchOf("first"), second = launchOf("second");
		AppSettings::saveQuickLaunch(first);
		AppSettings::saveQuickLaunch(second);
		QuickLaunchWidget widget;
		QComboBox* combo = widget.findChild<QComboBox*>("quickLaunchCombo");
		QLabel* summary = widget.findChild<QLabel*>("quickLaunchSummary");
		QPushButton* button = widget.findChild<QPushButton*>("quickLaunchButton");
		QCOMPARE(combo->count(), 2);
		QVERIFY(!combo->itemIcon(0).isNull());
		QCOMPARE(combo->currentText(), QString("first"));
		QVERIFY(summary->text().contains("first1.mpq"));

		combo->setCurrentIndex(1);
		for (const char* shown : {"Game of second", "second1.mpq", "second2.mpq", "second.qdp"})
			QVERIFY2(summary->text().contains(shown), qPrintable(summary->text()));
		QVERIFY(!summary->text().contains("first"));
		QVERIFY(!summary->text().contains("not found"));

		QString launched;
		connect(&widget, &QuickLaunchWidget::launchRequested, this, [&launched](const AppSettings::QuickLaunch& launch) { launched = launch.name; });
		QVERIFY(button->isEnabled());
		button->click();
		QCOMPARE(launched, QString("second"));
	}

	// Whether the user chose it in the list or has just saved it
	void theSelectedLaunchIsSelectedNextTime()
	{
		for (const char* name : {"first", "second", "third"})
			AppSettings::saveQuickLaunch(launchOf(name));
		{
			QuickLaunchWidget widget;
			widget.findChild<QComboBox*>("quickLaunchCombo")->setCurrentIndex(1);
		}
		{
			QuickLaunchWidget widget;
			QCOMPARE(widget.findChild<QComboBox*>("quickLaunchCombo")->currentText(), QString("second"));
			QVERIFY(widget.findChild<QLabel*>("quickLaunchSummary")->text().contains("second1.mpq"));
			widget.reload("third");
		}
		QuickLaunchWidget widget;
		QCOMPARE(widget.findChild<QComboBox*>("quickLaunchCombo")->currentText(), QString("third"));
	}

	void theFirstLaunchIsSelectedIfTheLastSelectedIsGone()
	{
		for (const char* name : {"first", "second", "third"})
			AppSettings::saveQuickLaunch(launchOf(name));
		{
			QuickLaunchWidget widget;
			widget.findChild<QComboBox*>("quickLaunchCombo")->setCurrentIndex(1);
		}
		AppSettings::removeQuickLaunch("second");
		QuickLaunchWidget widget;
		QCOMPARE(widget.findChild<QComboBox*>("quickLaunchCombo")->currentText(), QString("first"));
	}

	// Names are the user's, not HTML
	void namesAreShownAsTheyAre()
	{
		AppSettings::QuickLaunch launch = launchOf("mod");
		launch.program.name = "<b>Game</b>";
		AppSettings::saveQuickLaunch(launch);
		QuickLaunchWidget widget;
		QVERIFY(widget.findChild<QLabel*>("quickLaunchSummary")->text().contains("&lt;b&gt;Game&lt;/b&gt;"));
	}

	void aMissingFileIsSaidAndCannotBeLaunched_data()
	{
		QTest::addColumn<QString>("file");
		QTest::newRow("program") << "mod.exe";
		QTest::newRow("MPQ") << "mod2.mpq";
		QTest::newRow("plugin") << "mod.qdp";
	}

	void aMissingFileIsSaidAndCannotBeLaunched()
	{
		QFETCH(QString, file);
		AppSettings::saveQuickLaunch(launchOf("mod"));
		QuickLaunchWidget widget;
		QPushButton* button = widget.findChild<QPushButton*>("quickLaunchButton");
		QVERIFY(button->isEnabled());

		// Also when it goes missing while it's shown
		QVERIFY(QFile::remove(dir->filePath(file)));
		QSignalSpy spy(&widget, &QuickLaunchWidget::launchRequested);
		button->click();
		QCOMPARE(spy.count(), 0);
		QVERIFY(!button->isEnabled());
		QCOMPARE(widget.findChild<QLabel*>("quickLaunchSummary")->text().count("not found"), 1);

		createFile(file);
		widget.reload();
		QVERIFY(button->isEnabled());
	}

	void removingAsksFirst()
	{
		AppSettings::saveQuickLaunch(launchOf("first"));
		AppSettings::saveQuickLaunch(launchOf("second"));
		QuickLaunchWidget widget;
		QPushButton* remove = widget.findChild<QPushButton*>("quickLaunchRemoveButton");
		answer(QMessageBox::No);
		remove->click();
		QCOMPARE(AppSettings::quickLaunches().size(), 2);

		answer(QMessageBox::Yes);
		remove->click();
		QCOMPARE(AppSettings::quickLaunches().size(), 1);
		QCOMPARE(widget.findChild<QComboBox*>("quickLaunchCombo")->currentText(), QString("second"));
		answer(QMessageBox::Yes);
		remove->click();
		QVERIFY(widget.isHidden());
	}

	// The user's own, or else the game's, or else StarDraft's
	void theIconFallsBackToTheGamesAndThenToStarDrafts()
	{
		AppSettings::QuickLaunch launch;
		launch.iconPath = createImage("own.png", Qt::red);
		launch.program.iconPath = createImage("game.png", Qt::blue);
		QCOMPARE(colorOf(launch), QColor(Qt::red));
		QVERIFY(QFile::remove(launch.iconPath));
		QCOMPARE(colorOf(launch), QColor(Qt::blue));
		launch.iconPath = createFile("notanimage.png");
		QCOMPARE(colorOf(launch), QColor(Qt::blue));
		launch.program.iconPath.clear();
		QCOMPARE(quickLaunchIcon(launch).pixmap(32, 32).toImage(), QIcon(":/icons/StarDraft.png").pixmap(32, 32).toImage());
	}

	void theDialogTakesANameAndAnIcon()
	{
		const AppSettings::QuickLaunch launch = launchOf("mod");
		QuickLaunchDialog dialog(launch);
		QLineEdit* name = dialog.findChild<QLineEdit*>("quickLaunchNameEdit");
		QLineEdit* icon = dialog.findChild<QLineEdit*>("quickLaunchIconEdit");
		QPushButton* save = dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save);
		QCOMPARE(name->text(), launch.program.name);
		QVERIFY(icon->text().isEmpty());
		QVERIFY(save->isEnabled());

		name->setText("  ");
		QVERIFY(!save->isEnabled());
		name->setText(" My mod ");
		QVERIFY(save->isEnabled());
		icon->setText(dir->filePath("missing.png"));
		QVERIFY(!save->isEnabled());
		icon->setText(createFile("notanimage.png"));
		QVERIFY(!save->isEnabled());
		const QString image = createImage("icon.png", Qt::red);
		icon->setText(image);
		QVERIFY(save->isEnabled());

		save->click();
		QCOMPARE(dialog.result(), (int)QDialog::Accepted);
		QCOMPARE(dialog.quickLaunch().name, QString("My mod"));
		QCOMPARE(dialog.quickLaunch().iconPath, image);
		QCOMPARE(dialog.quickLaunch().mpqs, launch.mpqs);
	}

	void aNameInUseIsOnlyReplacedIfTheUserSaysSo()
	{
		AppSettings::saveQuickLaunch(launchOf("mod"));
		QuickLaunchDialog dialog(launchOf("other"));
		dialog.findChild<QLineEdit*>("quickLaunchNameEdit")->setText("MOD");
		dialog.setAttribute(Qt::WA_DontShowOnScreen);
		dialog.show();
		answer(QMessageBox::No);
		dialog.accept();
		QVERIFY(dialog.isVisible());
		answer(QMessageBox::Yes);
		dialog.accept();
		QCOMPARE(dialog.result(), (int)QDialog::Accepted);
	}

	// What's ticked, and only that, with a folder's MPQs as they are now
	void theLastPagesButtonSavesWhatIsChosen()
	{
		AppSettings::PatchTargetPage target;
		target.currentTab = TargetSelectionPage::CustomTab;
		target.customTargetPath = createFile("game.exe");
		target.customParameters = "-x";
		target.customShuntCount = 2;
		AppSettings::setPatchTargetPage(target);
		const QString high = createFile("high.mpq"), low = createFile("low.mpq");
		seedMPQs({{high, true}, {createFile("unticked.mpq"), false}, {low, true}});

		PatchWizard wizard;
		wizard.setAttribute(Qt::WA_DontShowOnScreen);
		wizard.show();
		QAbstractButton* button = wizard.button(QWizard::CustomButton1);
		for (int i = 1; i < wizard.pageIds().size(); ++i)
		{
			QVERIFY(!button->isVisible());
			wizard.next();
		}
		QVERIFY(button->isVisible());
		QVERIFY(button->isEnabled());
		QCoreApplication::processEvents();
		QVERIFY(button->geometry().right() < wizard.button(QWizard::BackButton)->geometry().left());

		QTimer::singleShot(0, &wizard, [&wizard]() {
			if (QuickLaunchDialog* dialog = wizard.findChild<QuickLaunchDialog*>())
				dialog->accept();
		});
		button->click();
		const QList<AppSettings::QuickLaunch> launches = AppSettings::quickLaunches();
		QCOMPARE(launches.size(), 1);
		QCOMPARE(launches[0].name, QString("game.exe"));
		QCOMPARE(launches[0].program.executablePath, target.customTargetPath);
		QCOMPARE(launches[0].program.parameters, QString("-x"));
		QCOMPARE(launches[0].program.shuntCount, 2);
		QCOMPARE(launches[0].mpqs, QStringList({high, low}));
		QVERIFY(launches[0].plugins.isEmpty());

		// And it's there on the first page, where the button isn't
		while (wizard.currentId() != wizard.startId())
			wizard.back();
		QVERIFY(!button->isVisible());
		QVERIFY(wizard.findChild<QuickLaunchWidget*>()->isVisible());
	}
};

QTEST_MAIN(QuickLaunchTests)
#include "tst_quicklaunch.moc"
