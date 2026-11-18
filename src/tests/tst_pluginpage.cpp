/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_pluginpage.cpp : Tests the plugin page both wizards share, in a wizard of
// its own. Its settings are kept under a name of the tests' own, and removed
// after each test.

#include <QtTest>
#include <QApplication>
#include <QAbstractButton>
#include <QSettings>
#include <QWizard>
#include <QListWidget>
#include <QDir>
#include "app/gui/pluginpage.h"

class PluginPageTests : public QObject
{
	Q_OBJECT

private:
	// A wizard with only the plugin page, titled as the translations title them
	struct Wizard
	{
		QWizard wizard;
		PluginPage* page;

		Wizard(PluginPage::Mode mode, const QString& title)
		{
			wizard.setWindowTitle(title);
			page = new PluginPage(mode, &wizard);
			wizard.addPage(page);
			wizard.restart();
		}
	};

	static QListWidget* list(const Wizard& w)
	{
		return w.page->findChild<QListWidget*>();
	}

	static QString besideTests(const QString& name)
	{
		return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/" + name);
	}

private slots:
	void initTestCase()
	{
		QCoreApplication::setOrganizationName("MPQDraftTests");
		QCoreApplication::setApplicationName("PluginPageTests");
	}

	void cleanup()
	{
		QSettings().clear();
	}

	// "Launch" used to depend on the English title
	void thePatchWizardLaunchesInEveryLanguage_data()
	{
		QTest::addColumn<QString>("title");
		QTest::newRow("English") << "MPQDraft Patch Wizard";
		QTest::newRow("Swedish") << QString::fromUtf8("MPQDraft patchningsguide");
		QTest::newRow("Korean") << QString::fromUtf8("MPQDraft \xED\x8C\xA8\xEC\xB9\x98 \xEB\xA7\x88\xEB\xB2\x95\xEC\x82\xAC");
		QTest::newRow("Chinese") << QString::fromUtf8("MPQDraft \xE8\xA1\xA5\xE4\xB8\x81\xE5\x90\x91\xE5\xAF\xBC");
	}

	void thePatchWizardLaunchesInEveryLanguage()
	{
		QFETCH(QString, title);
		Wizard w(PluginPage::Mode::Patch, title);
		QCOMPARE(w.wizard.buttonText(QWizard::FinishButton), QString("&Launch"));
	}

	void theSEMPQWizardCreatesInEveryLanguage()
	{
		Wizard w(PluginPage::Mode::SEMPQ, QString::fromUtf8("MPQDraft \xE8\xA1\xA5\xE4\xB8\x81"));
		QCOMPARE(w.wizard.buttonText(QWizard::NextButton), QString("Create &SEMPQ"));
	}

	// Each wizard keeps its own list of plugins
	void eachModeKeepsItsOwnSettings()
	{
		QSettings settings;
		settings.setValue("SEMPQWizard/Plugin/plugins/0/path", besideTests("TestPlugin2.dll"));
		settings.setValue("SEMPQWizard/Plugin/plugins/0/checked", true);
		settings.sync();

		Wizard sempq(PluginPage::Mode::SEMPQ, "Anything");
		QCOMPARE(list(sempq)->count(), 1);
		Wizard patch(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(patch)->count(), 0);
	}

	// Seeds the patch wizard's list with these plugins, ticked
	static void rememberPlugins(const QStringList& names)
	{
		QSettings settings;
		for (int i = 0; i < names.size(); i++)
		{
			settings.setValue(QString("PatchWizard/Plugin/plugins/%1/path").arg(i), besideTests(names[i]));
			settings.setValue(QString("PatchWizard/Plugin/plugins/%1/checked").arg(i), true);
		}
		settings.sync();
	}

	// So that two versions of a plugin can be told apart
	void pluginsAreListedWithTheirVersionAndFileName()
	{
		rememberPlugins({"TestPlugin.dll", "TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		QCOMPARE(list(w)->count(), 2);
		QCOMPARE(list(w)->item(0)->text(), QString("Test plugin (TestPlugin.dll)"));
		QCOMPARE(list(w)->item(1)->text(), QString("Test plugin 2 2.0 (TestPlugin2.dll)"));
	}

	void aPluginsAuthorDescriptionAndPathAreInItsTooltip()
	{
		rememberPlugins({"TestPlugin2.dll"});
		Wizard w(PluginPage::Mode::Patch, "Anything");
		const QString tooltip = list(w)->item(0)->toolTip();
		QVERIFY2(tooltip.contains("MPQDraft"), qPrintable(tooltip));
		QVERIFY2(tooltip.contains("A plugin for the unit tests"), qPrintable(tooltip));
		QVERIFY2(tooltip.contains(besideTests("TestPlugin2.dll")), qPrintable(tooltip));
	}

	// The SEMPQ wizard needs a plugin when it has no MPQ
	void aPluginCanBeRequired()
	{
		Wizard w(PluginPage::Mode::SEMPQ, "Anything");
		QVERIFY(w.page->isComplete());
		w.page->setPluginRequired([]() { return true; });
		QVERIFY(!w.page->isComplete());
	}
};

QTEST_MAIN(PluginPageTests)
#include "tst_pluginpage.moc"
