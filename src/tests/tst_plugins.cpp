/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_plugins.cpp : Tests that a plugin giving unexpected module counts can't
// overflow MPQDraft's buffers. The plugin interface has no capacity parameter,
// so MPQDraft has to be careful about what it believes.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <QDir>
#include <cstring>
#include <string>
#include <vector>
#include "core/PluginManager.h"
#include "dll/PatcherLimits.h"

class PluginTests : public QObject
{
	Q_OBJECT

private:
	static std::string pluginPath()
	{
		return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/TestPlugin.dll").toStdString();
	}

	static void setModuleCounts(int count, int returned)
	{
		qputenv("MPQDRAFT_TEST_MODULES", QString("%1,%2").arg(count).arg(returned).toLatin1());
	}

	// Modules are fetched once per call, so each test gets its own manager
	static std::vector<MPQDRAFTPLUGINMODULE> modulesWithCounts(int count, int returned)
	{
		setModuleCounts(count, returned);

		PluginManager manager;
		std::string errorMessage;
		if (!manager.addPlugin(pluginPath(), errorMessage))
			qFatal("Could not load the test plugin: %s", errorMessage.c_str());

		return manager.getPluginModules(pluginPath());
	}

private slots:
	void cleanup()
	{
		qunsetenv("MPQDRAFT_TEST_MODULES");
		qunsetenv("MPQDRAFT_TEST_UNTERMINATED");
	}

	void pluginWithoutModulesGivesOnlyItself()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(0, 0);
		QCOMPARE((int)modules.size(), 1);
		QVERIFY(modules[0].bExecute);
		QCOMPARE(QByteArray(modules[0].szModuleFileName), QByteArray::fromStdString(pluginPath()));
	}

	void modulesAreReturnedWithTheComponentID()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(3, 3);
		QCOMPARE((int)modules.size(), 4);
		QCOMPARE(modules[0].dwComponentID, modules[3].dwComponentID);
		QCOMPARE(QByteArray(modules[3].szModuleFileName), QByteArray("module3.dat"));
	}

	void theMaximumNumberOfModulesWorks()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(MAX_AUXILIARY_MODULES, MAX_AUXILIARY_MODULES);
		QCOMPARE((int)modules.size(), MAX_AUXILIARY_MODULES + 1);
	}

	// Would otherwise leave an entry with no file name, for a file that doesn't exist
	void pluginReturningFewerModulesGivesOnlyThose()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(5, 2);
		QCOMPARE((int)modules.size(), 3);
		QCOMPARE(QByteArray(modules[2].szModuleFileName), QByteArray("module2.dat"));
	}

	// The plugin writes past what it promised, which used to run off the end of the buffer
	void pluginReturningMoreModulesIsTreatedAsFailing()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(2, 20);
		QCOMPARE((int)modules.size(), 1);
	}

	void pluginReportingTooManyModulesIsTreatedAsFailing()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(MAX_AUXILIARY_MODULES + 1, MAX_AUXILIARY_MODULES + 1);
		QCOMPARE((int)modules.size(), 1);

		const std::vector<MPQDRAFTPLUGINMODULE> huge = modulesWithCounts(100000, 100000);
		QCOMPARE((int)huge.size(), 1);
	}

	void selectionWithTooManyModulesIsInvalid()
	{
		setModuleCounts(MAX_AUXILIARY_MODULES, MAX_AUXILIARY_MODULES);

		PluginManager manager;
		std::string errorMessage;
		QVERIFY(manager.addPlugin(pluginPath(), errorMessage));
		QVERIFY(!manager.validateSelection({pluginPath()}).valid);  // One more than the limit, with the plugin itself
	}

	void moduleFileNamesAreAlwaysTerminated()
	{
		qputenv("MPQDRAFT_TEST_UNTERMINATED", "1");
		const std::vector<MPQDRAFTPLUGINMODULE> modules = modulesWithCounts(1, 1);
		QCOMPARE((int)modules.size(), 2);
		QVERIFY(memchr(modules[1].szModuleFileName, '\0', sizeof(modules[1].szModuleFileName)) != NULL);
	}
};

QTEST_GUILESS_MAIN(PluginTests)
#include "tst_plugins.moc"
