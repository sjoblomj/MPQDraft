/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_commands.cpp : Tests parsing the command line, on any system. What
// depends on Windows' paths and code pages, such as backslashes and letters a
// code page lacks, is tested in tst_paths.cpp.

#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <string>
#include "tests/testhelpers.h"
#include "sempq/SEMPQCreator.h"

class CommandTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;
	QString originalFolder;

	// A path in the temporary folder, as the system writes it
	QString inTemp(const QString& name) const
	{
		return QDir::toNativeSeparators(tempDir->path() + "/" + name);
	}

	QString createFile(const QString& name) const
	{
		QFile file(tempDir->path() + "/" + name);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test file");
		file.write("x");
		return inTemp(name);
	}

	static std::string text(const QString& value)
	{
		return value.toStdString();
	}

private slots:
	void init()
	{
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
		originalFolder = QDir::currentPath();
		QVERIFY(QDir::setCurrent(tempDir->path()));
	}

	void cleanup()
	{
		QDir::setCurrent(originalFolder);
	}

	// --- Command line or GUI -------------------------------------------------

	void commandsAndOptionsAreForTheCommandLine()
	{
		QVERIFY(isCommandLine({"patch", "--target", "C:\\Game.exe"}));
		QVERIFY(isCommandLine({"sempq"}));
		QVERIFY(isCommandLine({"list-games"}));
		QVERIFY(isCommandLine({"--help"}));
		QVERIFY(isCommandLine({"-h"}));
		QVERIFY(isCommandLine({"--version"}));
		QVERIFY(isCommandLine({"-v"}));
	}

	// As in 2009: anything else, such as a file dropped on the exe or a
	// shortcut's argument, opens the GUI
	void otherArgumentsAreForTheGui()
	{
		QVERIFY(!isCommandLine({}));
		QVERIFY(!isCommandLine({"C:\\Mods\\mod.mpq"}));
		QVERIFY(!isCommandLine({"C:\\Mods\\a.mpq", "C:\\Mods\\b.qdp"}));
		QVERIFY(!isCommandLine({"/window"}));
		QVERIFY(!isCommandLine({"Patch"}));
		QVERIFY(!isCommandLine({""}));
	}

	// --- patch --------------------------------------------------------------

	void patchTakesItsTargetMPQsAndParameters()
	{
		const QString target = createFile("Game.exe");
		const QString first = createFile("a.mpq"), second = createFile("b.mpq");

		CommandParser parser;
		QVERIFY2(parseArguments(parser, {"patch", "--target", target, "--mpq", first, "--mpq", second,
			"--params", "-window", "--shunt-count", "2"}), parser.GetMessage().c_str());
		QCOMPARE(parser.GetCommandType(), CommandType::Patch);

		const PatchCommand& cmd = parser.GetPatchCommand();
		QCOMPARE(cmd.target, text(target));
		QCOMPARE((int)cmd.mpqs.size(), 2);
		QCOMPARE(cmd.mpqs[0], text(first));
		QCOMPARE(cmd.mpqs[1], text(second));
		QCOMPARE(cmd.parameters, std::string("-window"));
		QCOMPARE(cmd.shuntCount, 2);
		QVERIFY(!cmd.noSpawning);
	}

	// A game started with a shunt count restarts itself, which no spawning would leave unpatched
	void noSpawningCantHaveAShuntCount()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"patch", "--target", createFile("Game.exe"), "--mpq", createFile("mod.mpq"),
			"--shunt-count", "2", "--no-spawning"}));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains("--no-spawning"), parser.GetMessage().c_str());
	}

	void patchMakesRelativePathsFull()
	{
		createFile("Game.exe");
		createFile("mod.mpq");

		CommandParser parser;
		QVERIFY2(parseArguments(parser, {"patch", "--target", "Game.exe", "--mpq", "mod.mpq"}), parser.GetMessage().c_str());
		QCOMPARE(parser.GetPatchCommand().target, text(inTemp("Game.exe")));
		QCOMPARE(parser.GetPatchCommand().mpqs.at(0), text(inTemp("mod.mpq")));
	}

	void patchRejectsMissingFilesAndFolders()
	{
		const QString target = createFile("Game.exe");
		QVERIFY(QDir(tempDir->path()).mkdir("folder"));

		CommandParser missing;
		QVERIFY(!parseArguments(missing, {"patch", "--target", target, "--mpq", inTemp("missing.mpq")}));
		QVERIFY2(QString::fromStdString(missing.GetMessage()).contains("does not exist"), missing.GetMessage().c_str());

		CommandParser isFolder;
		QVERIFY(!parseArguments(isFolder, {"patch", "--target", target, "--mpq", inTemp("folder")}));
		QVERIFY2(QString::fromStdString(isFolder.GetMessage()).contains("directory"), isFolder.GetMessage().c_str());
	}

	void patchNeedsATarget()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"patch", "--mpq", createFile("mod.mpq")}));
	}

	// As the patch wizard does, which can start a game with neither an MPQ nor a plugin
	void patchNeedsNeitherAnMPQNorAPlugin()
	{
		CommandParser parser;
		QVERIFY2(parseArguments(parser, {"patch", "--target", createFile("Game.exe")}), parser.GetMessage().c_str());
		QCOMPARE(parser.GetCommandType(), CommandType::Patch);
	}

	void pluginOptionsAreKeptAsGiven()
	{
		CommandParser parser;
		QVERIFY2(parseArguments(parser, {"patch", "--target", createFile("Game.exe"), "--plugin", createFile("plugin.qdp"),
			"--plugin-option", "fast=yes", "--plugin-option", "id:name=a b"}), parser.GetMessage().c_str());
		const PatchCommand& cmd = parser.GetPatchCommand();
		QCOMPARE((int)cmd.pluginOptions.size(), 2);
		QCOMPARE(cmd.pluginOptions[0], std::string("fast=yes"));
		QCOMPARE(cmd.pluginOptions[1], std::string("id:name=a b"));
	}

	// --- sempq --------------------------------------------------------------

	void sempqForAProgramTakesItsFiles()
	{
		CommandParser parser;
		QVERIFY2(parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", createFile("mod.mpq"),
			"--target", "Game.exe"}), parser.GetMessage().c_str());
		QCOMPARE(parser.GetCommandType(), CommandType::SEMPQ);

		const SEMPQCommand& cmd = parser.GetSEMPQCommand();
		QCOMPARE(cmd.mode, SEMPQTargetMode::CustomTarget);
		QCOMPARE(cmd.outputPath, text(inTemp("mod.exe")));
		QCOMPARE(cmd.sempqName, std::string("Mod"));
		QCOMPARE(cmd.mpqPath, text(inTemp("mod.mpq")));
		// The target is where the SEMPQ will look for it, on the player's computer
		QCOMPARE(cmd.targetPath, std::string("Game.exe"));
	}

	void sempqForAGameIsKnownByItsName()
	{
		CommandParser parser;
		QVERIFY2(parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", createFile("mod.mpq"),
			"--game", "starcraft"}), parser.GetMessage().c_str());
		QCOMPARE(parser.GetSEMPQCommand().mode, SEMPQTargetMode::SupportedGame);
	}

	// They're for a program found in the registry, and were silently ignored otherwise
	void sempqRegistryFileNamesAreOnlyForTheRegistry_data()
	{
		QTest::addColumn<QStringList>("target");
		QTest::addColumn<QStringList>("option");
		QTest::newRow("--exe-file with --target") << QStringList({"--target", "Game.exe"}) << QStringList({"--exe-file", "Game.exe"});
		QTest::newRow("--target-file with --game") << QStringList({"--game", "starcraft"}) << QStringList({"--target-file", "Game.exe"});
		QTest::newRow("--full-path with --target") << QStringList({"--target", "Game.exe"}) << QStringList({"--full-path"});
	}

	void sempqRegistryFileNamesAreOnlyForTheRegistry()
	{
		QFETCH(QStringList, target);
		QFETCH(QStringList, option);
		CommandParser parser;
		QVERIFY(!parseArguments(parser, QStringList({"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", createFile("mod.mpq")}) + target + option));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains("--reg-key"), parser.GetMessage().c_str());
	}

	// The registry has the program itself, so the file names aren't used, and don't take room
	void sempqWithTheFullPathInTheRegistryHasNoFileNames()
	{
		CommandParser parser;
		QVERIFY2(parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", createFile("mod.mpq"),
			"--reg-key", "Software\\Game", "--reg-value", "Program", "--full-path", "--exe-file", "Game.exe", "--target-file", "Game.exe"}),
			parser.GetMessage().c_str());
		QCOMPARE(parser.GetSEMPQCommand().exeFileName, std::string());
		QCOMPARE(parser.GetSEMPQCommand().targetFileName, std::string());
	}

	// A game's registry entry and file names take room in the SEMPQ too, beside the parameters
	void sempqCountsTheGamesRegistryEntryWithTheParameters()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", createFile("mod.mpq"),
			"--game", "starcraft", "--params", QString((int)sempqTextRoom() - 1, 'x')}));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains("--params"), parser.GetMessage().c_str());
	}

	// Windows only runs a program whose name ends in .exe
	void sempqOutputHasToEndInExe()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"sempq", "--output", "mod", "--name", "Mod", "--mpq", createFile("mod.mpq"), "--target", "Game.exe"}));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains(".exe"), parser.GetMessage().c_str());
	}

	// --- Other commands -----------------------------------------------------

	void listGamesIsACommandOfItsOwn()
	{
		CommandParser parser;
		QVERIFY(parseArguments(parser, {"list-games"}));
		QCOMPARE(parser.GetCommandType(), CommandType::ListGames);
	}

	void helpAndVersionAreAskedFor()
	{
		CommandParser help;
		parseArguments(help, {"--help"});
		QVERIFY(help.IsHelpRequested());
		QVERIFY(!help.GetMessage().empty());

		CommandParser version;
		parseArguments(version, {"--version"});
		QVERIFY(version.IsVersionRequested());
	}

	void anUnknownOptionIsRefused()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"patch", "--no-such-option"}));
		QVERIFY(!parser.GetMessage().empty());
	}
};

QTEST_GUILESS_MAIN(CommandTests)
#include "tst_commands.moc"
