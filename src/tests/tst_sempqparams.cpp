/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_sempqparams.cpp : Checking a SEMPQ's parameters before anything is
// written (checkSEMPQParams in sempq/SEMPQCreator.h), on any system. The wizard
// does it before the page that makes the SEMPQ, so what's wrong can still be put
// right. What needs Windows' files, such as the SEMPQ being saved over its MPQ,
// is in tst_sempq.cpp.

#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstring>
#include <string>
#include "core/MPQDraftPlugin.h"
#include "core/PatcherFlags.h"
#include "core/PatcherLimits.h"
#include "sempq/SEMPQCreator.h"
#include "sempq/SEMPQData.h"

class SEMPQParamsTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;

	std::string inTemp(const QString &name) const
	{
		return QDir::toNativeSeparators(tempDir->path() + "/" + name).toLocal8Bit().toStdString();
	}

	// A SEMPQ that can be made: an MPQ that's there, for a program by its path
	SEMPQCreationParams usable() const
	{
		QFile mpq(QString::fromLocal8Bit(inTemp("mod.mpq").c_str()));
		if (!mpq.open(QIODevice::WriteOnly) || mpq.write(QByteArray("MPQ\x1a") + QByteArray(200, 'm')) != 204)
			qFatal("Could not write the MPQ");

		SEMPQCreationParams params;
		params.outputPath = inTemp("mod.exe");
		params.sempqName = "Mod";
		params.mpqPath = inTemp("mod.mpq");
		params.target.programPath = "C:\\Game\\Game.exe";
		return params;
	}

	static MPQDRAFTPLUGINMODULE module(DWORD dwComponentID, DWORD dwModuleID, const char *lpszPath)
	{
		MPQDRAFTPLUGINMODULE module = {};
		module.dwComponentID = dwComponentID;
		module.dwModuleID = dwModuleID;
		module.bExecute = dwModuleID == 0;
		strncpy(module.szModuleFileName, lpszPath, sizeof(module.szModuleFileName) - 1);
		return module;
	}

	static QString check(const SEMPQCreationParams &params, CoreMessageCode &code)
	{
		CoreMessage error;
		const bool usable = checkSEMPQParams(params, error);
		code = error.code;
		return usable ? QString() : QString::fromStdString(error.text());
	}

private slots:
	void init()
	{
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
	}

	// The plugins take from 5% to 20%, and the MPQ from 20% to 100%, by what's been written of them
	void progressIsSharedOutBetweenTheSteps()
	{
		QCOMPARE(SEMPQCreator::pluginsProgress(0, 4), 5);
		QCOMPARE(SEMPQCreator::pluginsProgress(2, 4), 12);
		QCOMPARE(SEMPQCreator::pluginsProgress(4, 4), 20);
		QCOMPARE(SEMPQCreator::pluginsProgress(0, 0), 20);
		QCOMPARE(SEMPQCreator::mpqProgress(0, 1000), 20);
		QCOMPARE(SEMPQCreator::mpqProgress(500, 1000), 60);
		QCOMPARE(SEMPQCreator::mpqProgress(1000, 1000), 100);
		// Near 4 GB, which a float would count wrong
		QCOMPARE(SEMPQCreator::mpqProgress(0xFFFFFFFEu, 0xFFFFFFFFu), 99);
		QCOMPARE(SEMPQCreator::mpqProgress(0, 0), 100);
	}

	void parametersThatCanBeUsedPass()
	{
		CoreMessageCode code;
		QCOMPARE(check(usable(), code), QString());
		QCOMPARE(code, CoreMessageCode::None);
	}

	void eachProblemIsFound_data()
	{
		QTest::addColumn<int>("problem");
		QTest::addColumn<int>("code");
		QTest::addColumn<QString>("textHas");

		QTest::newRow("no output") << 0 << (int)CoreMessageCode::OutputPathEmpty << "";
		QTest::newRow("no name") << 1 << (int)CoreMessageCode::SEMPQNameEmpty << "";
		QTest::newRow("output not exe") << 2 << (int)CoreMessageCode::OutputNotExe << "mod.mpq2";
		QTest::newRow("path too long") << 3 << (int)CoreMessageCode::PathTooLong << "";
		QTest::newRow("no program") << 4 << (int)CoreMessageCode::NoTarget << "";
		QTest::newRow("both registry and path") << 5 << (int)CoreMessageCode::BothTargets << "";
		QTest::newRow("registry without file names") << 6 << (int)CoreMessageCode::RegistryFileNamesMissing << "";
		QTest::newRow("program without a file name") << 7 << (int)CoreMessageCode::TargetWithoutFileName << "";
		QTest::newRow("parameters too long") << 8 << (int)CoreMessageCode::Text << "too long";
		QTest::newRow("registry key too long") << 9 << (int)CoreMessageCode::Text << "too long";
		QTest::newRow("no spawning with a shunt count") << 10 << (int)CoreMessageCode::Text << "shunt";
		QTest::newRow("too many plugins") << 11 << (int)CoreMessageCode::Text << "";
		QTest::newRow("two plugin files with the same numbers") << 12 << (int)CoreMessageCode::PluginFilesSameNumbers << "b.dll";
	}

	void eachProblemIsFound()
	{
		QFETCH(int, problem);
		QFETCH(int, code);
		QFETCH(QString, textHas);

		SEMPQCreationParams params = usable();
		switch (problem)
		{
			case 0: params.outputPath.clear(); break;
			case 1: params.sempqName.clear(); break;
			case 2: params.outputPath = inTemp("mod.mpq2"); break;
			case 3: params.mpqPath = "C:\\" + std::string(300, 'm') + ".mpq"; break;
			case 4: params.target.programPath.clear(); break;
			case 5: params.target.useRegistry = true; params.target.registryKey = "Key"; params.target.registryValue = "Value";
				params.target.spawnFileName = params.target.targetFileName = "Game.exe"; break;
			case 6: params.target.programPath.clear(); params.target.useRegistry = true; params.target.registryKey = "Key";
				params.target.registryValue = "Value"; break;
			case 7: params.target.programPath = "C:\\Game\\"; break;
			case 8: params.target.parameters = std::string(1000, 'x'); break;
			case 9: params.target.programPath.clear(); params.target.useRegistry = true; params.target.registryKey = std::string(1000, 'k');
				params.target.registryValue = "Value"; params.target.spawnFileName = params.target.targetFileName = "Game.exe"; break;
			case 10: params.target.flags = MPQD_NO_SPAWNING; params.target.shuntCount = 1; break;
			case 11:
				for (DWORD i = 0; i <= MAX_MPQDRAFT_PLUGINS; i++)
					params.pluginModules.push_back(module(0x51440001 + i, 0, "C:\\Plugins\\a.qdp"));
				break;
			case 12: params.pluginModules = {module(0x51440001, 1, "C:\\Plugins\\a.dll"), module(0x51440001, 1, "C:\\Plugins\\b.dll")}; break;
		}

		CoreMessageCode found;
		const QString text = check(params, found);
		QVERIFY2(!text.isEmpty(), "The parameters were taken as usable");
		QCOMPARE((int)found, code);
		QVERIFY2(text.contains(textHas), qPrintable(text));
	}

	// The same file twice is no harm, as the stub unpacks it once
	void thePluginFileGivenTwiceUnderTheSameNumbersPasses()
	{
		SEMPQCreationParams params = usable();
		params.pluginModules = {module(0x51440001, 1, "C:\\Plugins\\a.dll"), module(0x51440001, 1, "C:\\PLUGINS\\A.DLL")};
		CoreMessageCode code;
		QCOMPARE(check(params, code), QString());
	}

	// What the stub has room for, and what it doesn't
	void theTextJustFittingPasses()
	{
		SEMPQCreationParams params = usable();
		params.target.parameters.clear();
		const size_t withoutParameters = sempqTextSize(params.target);
		// With their terminator, which empty parameters don't take
		params.target.parameters = std::string(SEMPQ_STRINGS_ROOM - withoutParameters - 1, 'x');
		QCOMPARE(sempqTextSize(params.target), (size_t)SEMPQ_STRINGS_ROOM);
		CoreMessageCode code;
		QCOMPARE(check(params, code), QString());

		params.target.parameters += "x";
		QVERIFY(!check(params, code).isEmpty());
	}

	// As the stub keeps them: each string with its terminator, and an empty one
	// in none. A program by its path is kept as its folder, its file name, and
	// the file name to patch.
	void theTextsSizeIsWhatTheStubKeeps()
	{
		PatchTarget byPath;
		byPath.programPath = "C:\\Game\\Game.exe";
		byPath.parameters = "-x";
		QCOMPARE(sempqTextSize(byPath), std::string("C:\\Game").size() + 1 + 2 * (std::string("Game.exe").size() + 1) + 3);

		// A launcher's game, beside it
		byPath.targetFileName = "Patched.exe";
		QCOMPARE(sempqTextSize(byPath), std::string("C:\\Game").size() + 1 + std::string("Game.exe").size() + 1 + std::string("Patched.exe").size() + 1 + 3);

		PatchTarget byRegistry;
		byRegistry.useRegistry = true;
		byRegistry.registryKey = "Key";
		byRegistry.registryValue = "Value";
		byRegistry.spawnFileName = "Launcher.exe";
		byRegistry.targetFileName = "Game.exe";
		QCOMPARE(sempqTextSize(byRegistry), (size_t)(4 + 6 + 13 + 9));
	}
};

QTEST_GUILESS_MAIN(SEMPQParamsTests)
#include "tst_sempqparams.moc"
