/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_sempqtarget.cpp : A SEMPQ's target and parameters, from what the SEMPQ
// wizard's pages or the command line give (sempq/SEMPQParamsBuilder.h), on
// any system. Both front ends build them this way.

#include <QtTest>
#include <string>
#include <vector>
#include "core/GameData.h"
#include "core/MPQDraftPlugin.h"
#include "core/PatcherFlags.h"
#include "sempq/SEMPQCreator.h"
#include "sempq/SEMPQParamsBuilder.h"

class SEMPQTargetTests : public QObject
{
	Q_OBJECT

private:
	// A game's component, from the table, by its first alias
	static const GameComponent* component(const char* alias, const SupportedGame** game = nullptr)
	{
		const SupportedGame* found = nullptr;
		const GameComponent* foundComponent = nullptr;
		if (!findComponentByAlias(alias, found, foundComponent))
			qFatal("No game %s", alias);
		if (game)
			*game = found;
		return foundComponent;
	}

	static PatchTarget build(const SEMPQTargetSettings& settings, CoreMessageCode expected = CoreMessageCode::None)
	{
		PatchTarget target;
		CoreMessage error;
		const bool built = buildSEMPQTarget(settings, target, error);
		if (built != (expected == CoreMessageCode::None) || error.code != expected)
			qWarning("Built: %d, %s", built, error.text().c_str());
		return target;
	}

	static bool fails(const SEMPQTargetSettings& settings, CoreMessageCode expected)
	{
		PatchTarget target;
		CoreMessage error;
		return !buildSEMPQTarget(settings, target, error) && error.code == expected;
	}

private slots:
	// The game's registry entry and programs, with the settings given for it
	void aSupportedGameIsFoundThroughItsRegistryEntry()
	{
		const SupportedGame* game = nullptr;
		SEMPQTargetSettings settings;
		settings.mode = SEMPQTargetMode::SupportedGame;
		settings.component = component("diablo2", &game);
		settings.extendedRedir = !settings.component->extendedRedir;
		settings.noSpawning = true;
		settings.shuntCount = 3;
		settings.parameters = "-w";

		const PatchTarget target = build(settings);
		QVERIFY(target.useRegistry);
		QCOMPARE(target.registryKey, game->registryKey);
		QCOMPARE(target.registryValue, game->registryValue);
		QVERIFY(!target.valueIsFullPath);
		QCOMPARE(target.spawnFileName, settings.component->fileName);
		QCOMPARE(target.targetFileName, settings.component->targetFileName);
		QCOMPARE(target.shuntCount, 3);
		QCOMPARE(target.parameters, std::string("-w"));
		QCOMPARE(target.flags, (uint32_t)((settings.extendedRedir ? MPQD_EXTENDED_REDIR : 0) | MPQD_NO_SPAWNING));
	}

	void aSupportedGameNeedsOneFromTheTable()
	{
		SEMPQTargetSettings settings;
		settings.mode = SEMPQTargetMode::SupportedGame;
		QVERIFY(fails(settings, CoreMessageCode::NoGameComponent));

		const GameComponent copy = *component("starcraft");
		settings.component = &copy;
		QVERIFY(fails(settings, CoreMessageCode::InternalError));
	}

	void aRegistryEntryOfItsOwn()
	{
		SEMPQTargetSettings settings;
		settings.mode = SEMPQTargetMode::CustomRegistry;
		settings.registryKey = "Software\\Mod";
		settings.registryValue = "Path";
		settings.spawnFileName = "Launcher.exe";
		settings.targetFileName = "Game.exe";
		settings.extendedRedir = true;
		settings.shuntCount = 1;
		settings.parameters = "-x";

		const PatchTarget target = build(settings);
		QVERIFY(target.useRegistry);
		QCOMPARE(target.registryKey, std::string("Software\\Mod"));
		QCOMPARE(target.registryValue, std::string("Path"));
		QVERIFY(!target.valueIsFullPath);
		QCOMPARE(target.spawnFileName, std::string("Launcher.exe"));
		QCOMPARE(target.targetFileName, std::string("Game.exe"));
		QCOMPARE(target.shuntCount, 1);
		QCOMPARE(target.flags, (uint32_t)MPQD_EXTENDED_REDIR);
		QCOMPARE(target.parameters, std::string("-x"));
	}

	void aRegistryEntryNeedsWhatItDoesntHave()
	{
		SEMPQTargetSettings settings;
		settings.mode = SEMPQTargetMode::CustomRegistry;
		settings.registryKey = "Software\\Mod";
		settings.registryValue = "Path";
		settings.spawnFileName = "Launcher.exe";
		settings.targetFileName = "Game.exe";

		SEMPQTargetSettings without = settings;
		without.registryKey.clear();
		QVERIFY(fails(without, CoreMessageCode::RegistryKeyEmpty));
		without = settings;
		without.registryValue.clear();
		QVERIFY(fails(without, CoreMessageCode::RegistryValueEmpty));
		without = settings;
		without.spawnFileName.clear();
		QVERIFY(fails(without, CoreMessageCode::ExeFileNameEmpty));
		without = settings;
		without.targetFileName.clear();
		QVERIFY(fails(without, CoreMessageCode::TargetFileNameEmpty));

		// With the program's own path in the registry, there are no file names
		settings.valueIsFullPath = true;
		settings.spawnFileName.clear();
		settings.targetFileName.clear();
		const PatchTarget target = build(settings);
		QVERIFY(target.valueIsFullPath);
	}

	void aProgramByItsPath()
	{
		SEMPQTargetSettings settings;
		settings.mode = SEMPQTargetMode::CustomTarget;
		settings.programPath = "C:\\Mods\\Other.exe";
		settings.noSpawning = true;
		settings.shuntCount = 2;

		PatchTarget target = build(settings);
		QVERIFY(!target.useRegistry);
		QCOMPARE(target.programPath, std::string("C:\\Mods\\Other.exe"));
		QCOMPARE(target.targetFileName, std::string());
		QCOMPARE(target.shuntCount, 2);
		QCOMPARE(target.flags, (uint32_t)MPQD_NO_SPAWNING);

		// A launcher's game, beside it where the player has it, whether or not it's here
		const GameComponent* launcher = component("diablo2");
		QVERIFY(launcher->fileName != launcher->targetFileName);
		settings.programPath = "C:\\Games\\Nowhere\\" + launcher->fileName;
		target = build(settings);
		QCOMPARE(target.targetFileName, launcher->targetFileName);

		settings.programPath.clear();
		QVERIFY(fails(settings, CoreMessageCode::CustomTargetEmpty));
	}

	// The rest of the parameters, as given
	void theParametersHaveTheSettingsTheTargetAndThePlugins()
	{
		SEMPQBasicSettings basic;
		basic.sempqName = "Mod";
		basic.mpqPath = "mod.mpq";
		basic.iconPath = "mod.ico";
		basic.outputPath = "mod.exe";
		SEMPQTargetSettings settings;
		settings.mode = SEMPQTargetMode::CustomTarget;
		settings.programPath = "C:\\Game\\Game.exe";
		settings.parameters = "-x";
		MPQDRAFTPLUGINMODULE module = {};
		module.dwComponentID = 7;

		SEMPQCreationParams params;
		CoreMessage error;
		QVERIFY(buildSEMPQParams(basic, settings, {module}, params, error));
		QCOMPARE(params.sempqName, std::string("Mod"));
		QCOMPARE(params.mpqPath, std::string("mod.mpq"));
		QCOMPARE(params.iconPath, std::string("mod.ico"));
		QCOMPARE(params.outputPath, std::string("mod.exe"));
		QCOMPARE(params.target.programPath, std::string("C:\\Game\\Game.exe"));
		QCOMPARE(params.target.parameters, std::string("-x"));
		QCOMPARE(params.pluginModules.size(), (size_t)1);
		QCOMPARE((int)params.pluginModules[0].dwComponentID, 7);

		settings.programPath.clear();
		QVERIFY(!buildSEMPQParams(basic, settings, {}, params, error));
		QCOMPARE(error.code, CoreMessageCode::CustomTargetEmpty);
	}
};

QTEST_GUILESS_MAIN(SEMPQTargetTests)
#include "tst_sempqtarget.moc"
