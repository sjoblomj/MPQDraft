/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_settingsdialog.cpp : Tests the dialog that shows new-style plugins'
// settings, without showing it.

#include <QtTest>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QApplication>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include "app/gui/pluginsettingsdialog.h"

class SettingsDialogTests : public QObject
{
	Q_OBJECT

private:
	static std::vector<PluginSetting> settings()
	{
		PluginDescription description;
		CoreMessage error;
		if (!ParsePluginDescription("id=a\nname=A\n"
			"[setting mod_file]\ntype=file\nlabel=Mod file\nextensions=mpq\n"
			"[setting player]\ntype=text\nlabel=Player\ndefault=Raynor\n"
			"[setting fast]\ntype=bool\nlabel=Fast\n"
			"[setting quality]\ntype=choice\nlabel=Quality\nchoice.low=Low\nchoice.high=High\ndefault=high\n"
			"[setting colour]\ntype=choice\nlabel=Colour\nchoice.red=Red\n"
			"[setting log]\ntype=output\nlabel=Log\ndefault=a.log\n", 99999999, description, error))
			qFatal("%s", error.text().c_str());
		return description.settings;
	}

private slots:
	void itStartsWithTheDefaults()
	{
		PluginSettingsDialog dialog("A", settings(), {}, nullptr);
		const PluginManager::SettingValues values = dialog.values();
		QCOMPARE(QString::fromStdString(values.at("mod_file")), QString(""));
		QCOMPARE(QString::fromStdString(values.at("player")), QString("Raynor"));
		QCOMPARE(QString::fromStdString(values.at("fast")), QString("0"));
		QCOMPARE(QString::fromStdString(values.at("quality")), QString("high"));
		// A choice without a default can be left without one
		QCOMPARE(QString::fromStdString(values.at("colour")), QString(""));
	}

	void itStartsWithTheValuesGiven()
	{
		const std::string file = QDir::toNativeSeparators(QDir::current().absoluteFilePath("mod.mpq")).toStdString();
		PluginSettingsDialog dialog("A", settings(),
			{{"mod_file", file}, {"player", "Zeratul"}, {"fast", "1"}, {"quality", "low"}, {"colour", "red"}}, nullptr);
		const PluginManager::SettingValues values = dialog.values();
		QCOMPARE(values.at("mod_file"), file);
		QCOMPARE(QString::fromStdString(values.at("player")), QString("Zeratul"));
		QCOMPARE(QString::fromStdString(values.at("fast")), QString("1"));
		QCOMPARE(QString::fromStdString(values.at("quality")), QString("low"));
		QCOMPARE(QString::fromStdString(values.at("colour")), QString("red"));
	}

	void filesAreGivenFullPaths()
	{
		PluginSettingsDialog dialog("A", settings(), {{"mod_file", "mods/mod.mpq"}}, nullptr);
		QCOMPARE(QString::fromStdString(dialog.values().at("mod_file")),
			QDir::toNativeSeparators(QDir::current().absoluteFilePath("mods/mod.mpq")));
	}

	// A name without a folder is in the game's folder, which the dialog doesn't know
	void anOutputFileIsKeptAsGiven()
	{
		PluginSettingsDialog dialog("A", settings(), {}, nullptr);
		QCOMPARE(QString::fromStdString(dialog.values().at("log")), QString("a.log"));
		PluginSettingsDialog given("A", settings(), {{"log", " logs\\b.log "}}, nullptr);
		QCOMPARE(QString::fromStdString(given.values().at("log")), QString("logs\\b.log"));
	}

	static std::vector<PluginSetting> dependentSettings()
	{
		PluginDescription description;
		CoreMessage error;
		if (!ParsePluginDescription("id=a\nname=A\n"
			"[setting log]\ntype=bool\nlabel=Log\n"
			"[setting format]\ntype=choice\nlabel=Format\nchoice.plain=Plain\nchoice.own=My own\ndefault=plain\nenabled_if=log:yes\n"
			"[setting pattern]\ntype=text\nlabel=Pattern\nenabled_if=format:own\n"
			"[setting log_file]\ntype=output\nlabel=Log file\nenabled_if=log:yes\n", 99999999, description, error))
			qFatal("%s", error.text().c_str());
		return description.settings;
	}

	void aSettingIsGreyedWhileTheOneItDependsOnSaysSo()
	{
		PluginSettingsDialog dialog("A", dependentSettings(), {{"pattern", "%f"}}, nullptr);
		QCheckBox *log = dialog.findChild<QCheckBox *>();
		QComboBox *format = dialog.findChild<QComboBox *>();
		QLineEdit *pattern = dialog.findChildren<QLineEdit *>().at(0);
		QLineEdit *logFile = dialog.findChildren<QLineEdit *>().at(1);
		QPushButton *browse = nullptr;
		QLabel *formatLabel = nullptr;
		for (QPushButton *button : dialog.findChildren<QPushButton *>())
			browse = button->text() == "Browse..." ? button : browse;
		for (QLabel *label : dialog.findChildren<QLabel *>())
			formatLabel = label->text() == "Format" ? label : formatLabel;
		QVERIFY(browse && formatLabel);

		QVERIFY(log->isEnabled());
		QVERIFY(!format->isEnabled() && !formatLabel->isEnabled() && !pattern->isEnabled() && !logFile->isEnabled() && !browse->isEnabled());

		log->setChecked(true);
		QVERIFY(format->isEnabled() && formatLabel->isEnabled() && logFile->isEnabled() && browse->isEnabled());
		QVERIFY(!pattern->isEnabled());

		format->setCurrentIndex(1);
		QVERIFY(pattern->isEnabled());

		// A setting that's greyed greys those that depend on it, and all keep their values
		log->setChecked(false);
		QVERIFY(!format->isEnabled() && !pattern->isEnabled());
		QCOMPARE(dialog.values().at("format"), std::string("own"));
		QCOMPARE(dialog.values().at("pattern"), std::string("%f"));
	}

	static QByteArray png(int width, int height)
	{
		QImage image(width, height, QImage::Format_RGB32);
		image.fill(Qt::red);
		QByteArray data;
		QBuffer buffer(&data);
		buffer.open(QIODevice::WriteOnly);
		image.save(&buffer, "PNG");
		return data;
	}

	// The size the dialog shows it at, on a screen of any density
	static QSize shownSize(const QByteArray &data)
	{
		PluginSettingsDialog dialog("A", settings(), {}, nullptr);
		dialog.showImage(data);
		const QLabel *label = dialog.findChild<QLabel *>("pluginImage");
		if (!label)
			return QSize();
		const QPixmap pixmap = label->pixmap(Qt::ReturnByValue);
		return (QSizeF(pixmap.size()) / pixmap.devicePixelRatio()).toSize();
	}

	void aPluginsImageIsShownAboveItsSettings()
	{
		PluginSettingsDialog dialog("A", settings(), {}, nullptr);
		QVERIFY(!dialog.findChild<QLabel *>("pluginImage"));
		dialog.showImage(png(300, 100));
		QVERIFY(dialog.findChild<QLabel *>("pluginImage"));
		QCOMPARE(dialog.layout()->itemAt(0)->widget(), (QWidget *)dialog.findChild<QLabel *>("pluginImage"));
	}

	// Never enlarged, but made to fit, in its own shape
	void aLargeImageIsMadeToFit()
	{
		QCOMPARE(shownSize(png(300, 100)), QSize(300, 100));
		QCOMPARE(shownSize(png(1200, 200)), QSize(600, 100));
		QCOMPARE(shownSize(png(400, 400)), QSize(200, 200));
		QCOMPARE(shownSize(png(2048, 1)), QSize(600, 1));
	}

	// So the plugin's author sees it, while its settings can still be used
	void anImageThatCantBeShownIsSaidToBe_data()
	{
		QTest::addColumn<QByteArray>("data");
		QTest::newRow("nothing") << QByteArray();
		QTest::newRow("not an image") << QByteArray("GIF89a");
		QTest::newRow("another format") << QByteArray("P3 1 1 255 255 0 0\n");
		QTest::newRow("too wide") << png(2049, 1);
	}

	void anImageThatCantBeShownIsSaidToBe()
	{
		QFETCH(QByteArray, data);
		PluginSettingsDialog dialog("A", settings(), {}, nullptr);
		dialog.showImage(data);
		const QLabel *label = dialog.findChild<QLabel *>("pluginImage");
		QVERIFY(label && label->pixmap(Qt::ReturnByValue).isNull());
		QVERIFY2(label->text().contains("PNG") && label->text().contains("2048"), qPrintable(label->text()));
	}

	void valuesAreShownAsTheUserKnowsThem()
	{
		const std::vector<PluginSetting> all = settings();
		QCOMPARE(PluginSettingsDialog::displayValue(all[2], "1"), QString("Yes"));
		QCOMPARE(PluginSettingsDialog::displayValue(all[2], "0"), QString("No"));
		QCOMPARE(PluginSettingsDialog::displayValue(all[3], "low"), QString("Low"));
		QCOMPARE(PluginSettingsDialog::displayValue(all[1], "Zeratul"), QString("Zeratul"));
		QCOMPARE(PluginSettingsDialog::displayValue(all[0], ""), QString("(None)"));
	}
};

QTEST_MAIN(SettingsDialogTests)
#include "tst_settingsdialog.moc"
