/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_readiness.cpp : What plugins are told they'll be used with, from the
// target that's about to be patched or made a SEMPQ for
// (PluginManager::ReadinessInput::setTarget), on any system. The wizards and
// the command line all tell them this way.

#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <string>
#include <vector>
#include "core/GameData.h"
#include "core/PatchTarget.h"
#include "core/PluginManager.h"

class ReadinessTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;

	// A file in the temporary folder, by its path in the system code page
	std::string writeFile(const std::string& name) const
	{
		const QString path = QDir::toNativeSeparators(tempDir->path() + "/" + QString::fromStdString(name));
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not write %s", qPrintable(path));
		return path.toLocal8Bit().toStdString();
	}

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

	static PluginManager::ReadinessInput inputFor(const PatchTarget& target)
	{
		PluginManager::ReadinessInput input;
		input.setTarget(target);
		return input;
	}

private slots:
	void init()
	{
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
	}

	// A program by its path is the game its file name says
	void aProgramByItsPathIsThatProgram()
	{
		const std::string program = writeFile(component("starcraft")->targetFileName);
		PatchTarget target;
		target.programPath = program;
		const PluginManager::ReadinessInput input = inputFor(target);
		QCOMPARE(input.targetPath, program);
		QCOMPARE(input.game, std::string("starcraft"));
		QVERIFY(input.possibleGames.empty());
	}

	// A launcher starts the game beside it, which is what the plugins are used with
	void aLaunchersGameIsTheOneBesideIt()
	{
		const GameComponent* launcher = component("diablo2");
		QVERIFY(launcher->fileName != launcher->targetFileName);
		const std::string launcherPath = writeFile(launcher->fileName);
		const std::string gamePath = writeFile(launcher->targetFileName);

		const PluginManager::ReadinessInput input = inputFor(sempqTargetForPath(launcherPath));
		QCOMPARE(input.targetPath, gamePath);
		QCOMPARE(input.game, std::string("diablo2"));
	}

	// As the stub, which patches the launcher where there's no game beside it
	void aLauncherWithoutItsGameIsItself()
	{
		const std::string launcherPath = writeFile(component("diablo2")->fileName);
		const PluginManager::ReadinessInput input = inputFor(sempqTargetForPath(launcherPath));
		QCOMPARE(input.targetPath, launcherPath);
	}

	// A supported game's registry entry is that game, wherever it's installed here
	void aSupportedGamesRegistryEntryIsThatGame()
	{
		const SupportedGame* game = nullptr;
		const GameComponent* frozenThrone = component("frozenthrone", &game);
		const PluginManager::ReadinessInput input = inputFor(patchTargetForComponent(*game, *frozenThrone));
		QCOMPARE(input.game, std::string("frozenthrone"));
		QVERIFY(input.possibleGames.empty());
	}

	// A registry entry of its own, whose folder isn't known, is the game its file names say
	void aRegistryEntryOfItsOwnIsKnownByItsFileName()
	{
		PatchTarget target;
		target.useRegistry = true;
		target.registryKey = "Software\\Mod";
		target.registryValue = "Path";
		target.spawnFileName = "Launcher.exe";
		target.targetFileName = component("starcraft")->targetFileName;
		PluginManager::ReadinessInput input = inputFor(target);
		QCOMPARE(input.game, std::string("starcraft"));
		QCOMPARE(input.targetPath, std::string());

		// The program the registry has the path of is known by nothing
		target.valueIsFullPath = true;
		target.spawnFileName.clear();
		target.targetFileName.clear();
		input = inputFor(target);
		QCOMPARE(input.game, std::string());
		QVERIFY(input.possibleGames.empty());
		QCOMPARE(input.targetPath, std::string());
	}
};

QTEST_GUILESS_MAIN(ReadinessTests)
#include "tst_readiness.moc"
