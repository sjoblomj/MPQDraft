/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_paths.cpp : Tests that paths and text reach the patcher in the form its
// ANSI APIs need: the system code page, backslashes, and absolute where the
// game would otherwise resolve them from its own directory.
//
// Which characters are "non-ASCII but usable" depends on the system code page,
// so the tests pick them with GetACP. Run the tests under several code pages to
// cover more. Non-ASCII literals are written as escapes, as compilers differ in
// how they read source files.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <string>
#include <vector>
#include "tests/testhelpers.h"
#include "app/gui/helpers/ansitext.h"
#include "core/GameDetection.h"
#include "core/GameData.h"
#include "core/TextEncoding.h"
#include "core/PatcherFlags.h"
#include "core/PatchTarget.h"
#include "core/AnsiPath.h"
#include "common/QDebug.h"
#include "app/cli/Console.h"

// A folder name the system code page can represent, or an empty string if the
// tests don't know this code page.
static QString usableName()
{
	switch (GetACP())
	{
		case 1252: return QString::fromWCharArray(L"\u00e5\u00e4\u00f6");
		case 932:  return QString::fromWCharArray(L"\u8868\u793a");  // The second byte of the first is 0x5C, a backslash
		case 936:  return QString::fromWCharArray(L"\u4e2d\u6587");
		default:   return QString();
	}
}

// A name the system code page can't represent
static QString unusableName()
{
	switch (GetACP())
	{
		case 1252: return QString::fromWCharArray(L"\u65e5\u672c");
		case 932:
		case 936:  return QString::fromWCharArray(L"\u00e5");
		default:   return QString();
	}
}

// The expected result, converted without going through the code under test
static QByteArray ansi(const QString& text)
{
	const std::wstring wide = text.toStdWString();
	if (wide.empty())
		return QByteArray();

	int size = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), (int)wide.length(), NULL, 0, NULL, NULL);
	QByteArray result(size, '\0');
	WideCharToMultiByte(CP_ACP, 0, wide.c_str(), (int)wide.length(), result.data(), size, NULL, NULL);
	return result;
}

static QByteArray bytes(const std::string& text)
{
	return QByteArray::fromStdString(text);
}

class PathTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;
	QString originalDir;

	// Path in the temporary folder, with backslashes
	QString inTemp(const QString& relativePath) const
	{
		return QDir::toNativeSeparators(tempDir->path() + "/" + relativePath);
	}

	QString withForwardSlashes(const QString& path) const
	{
		return QDir::fromNativeSeparators(path);
	}

	// Creates the file, and any folders it's in, and returns its path with backslashes
	QString createFile(const QString& relativePath) const
	{
		const QString path = inTemp(relativePath);
		QDir().mkpath(QFileInfo(path).absolutePath());
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test file");
		file.write("x");
		return path;
	}

	// Whether a SEMPQ made with these target arguments would have extended redirection
	bool sempqExtendedRedirection(const QStringList& targetArguments)
	{
		createFile("mod.mpq");
		CommandParser parser;
		if (!parseArguments(parser, QStringList({"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", "mod.mpq"}) + targetArguments))
			qFatal("The sempq command was refused: %s", parser.GetMessage().c_str());
		return (sempqFlags(parser.GetSEMPQCommand()) & MPQD_EXTENDED_REDIR) != 0;
	}

private slots:
	// --- Telling which game a program is ------------------------------------

	void aGamesProgramIsKnownByItsFileName()
	{
		QCOMPARE(QString::fromStdString(gameForProgram("C:\\Games\\StarCraft\\StarCraft.exe")), QString("starcraft"));
		QCOMPARE(QString::fromStdString(gameForProgram("C:\\Games\\StarCraft\\STAREDIT.EXE")), QString("staredit"));
		QCOMPARE(QString::fromStdString(gameForProgram("Diablo.exe")), QString("diablo"));
		QCOMPARE(QString::fromStdString(gameForProgram("C:/Games/Diablo II/Game.exe")), QString("diablo2"));
	}

	void otherProgramsAreNoGame()
	{
		QVERIFY(gameForProgram("C:\\Games\\Other\\Other.exe").empty());
		QVERIFY(gameForProgram("").empty());
		QVERIFY(gameForProgram("C:\\Games\\StarCraft").empty());
	}

	// Reign of Chaos and The Frozen Throne share their program
	void aProgramOfSeveralGamesIsNoGame()
	{
		QVERIFY(gameForProgram("C:\\Games\\Warcraft III\\War3.exe").empty());
	}

	// So that a plugin for neither isn't used with it
	void theGamesAProgramMayBeAreAllKnown()
	{
		QCOMPARE(gamesForProgram("C:\\Games\\Warcraft III\\war3.exe"), std::vector<std::string>({"warcraft3", "frozenthrone"}));
		QCOMPARE(gamesForProgram("C:\\Games\\StarCraft\\StarCraft.exe"), std::vector<std::string>({"starcraft"}));
		QVERIFY(gamesForProgram("C:\\Games\\Other\\Other.exe").empty());
	}

	// --- Games that are started through a launcher ---------------------------

	void aLaunchersGameIsThePatchTarget()
	{
		const QString launcher = createFile("d2/Diablo II.exe");
		const QString game = createFile("d2/Game.exe");
		QCOMPARE(QString::fromLocal8Bit(patchTargetForProgram(launcher.toLocal8Bit().toStdString()).c_str()), game);
	}

	void bothWarcraftLaunchersHaveTheSameGame()
	{
		const QString game = createFile("war3/War3.exe");
		QCOMPARE(QString::fromLocal8Bit(patchTargetForProgram(createFile("war3/Warcraft III.exe").toLocal8Bit().toStdString()).c_str()), game);
		QCOMPARE(QString::fromLocal8Bit(patchTargetForProgram(createFile("war3/FROZEN THRONE.EXE").toLocal8Bit().toStdString()).c_str()), game);
	}

	void aLauncherIsKnownWithForwardSlashes()
	{
		createFile("d2/Diablo II.exe");
		const QString game = createFile("d2/Game.exe");
		QCOMPARE(QString::fromLocal8Bit(patchTargetForProgram((tempDir->path() + "/d2/Diablo II.exe").toLocal8Bit().toStdString()).c_str()),
			tempDir->path() + "/d2/Game.exe");
	}

	// Such as a copy of the launcher on its own, or a version of the game without one
	void aLauncherWithoutItsGameIsItsOwnPatchTarget()
	{
		const QString launcher = createFile("alone/Diablo II.exe");
		QCOMPARE(QString::fromLocal8Bit(patchTargetForProgram(launcher.toLocal8Bit().toStdString()).c_str()), launcher);
	}

	// As a SEMPQ keeps it: the game's file name, beside the launcher it starts
	void aLaunchersGameIsGivenByItsFileName()
	{
		const QString launcher = createFile("d2/Diablo II.exe");
		QCOMPARE(launchedGameFileName(launcher.toLocal8Bit().toStdString()), std::string());
		const QString game = createFile("d2/Game.exe");
		QCOMPARE(launchedGameFileName(launcher.toLocal8Bit().toStdString()), std::string("Game.exe"));
		QCOMPARE(launchedGameFileName(game.toLocal8Bit().toStdString()), std::string());
		QCOMPARE(launchedGameFileName("Other.exe"), std::string());
	}

	// --- Paths in the system code page ---------------------------------------

	void anAnsiPathIsMadeFromUTF8AndBack()
	{
		AnsiPath path;
		QVERIFY(AnsiPath::fromUtf8("C:\\Games\\Diablo.exe", path));
		QCOMPARE(path.str(), std::string("C:\\Games\\Diablo.exe"));
		QCOMPARE(path.toUtf8(), std::string("C:\\Games\\Diablo.exe"));
		QVERIFY(path == AnsiPath(std::string("C:\\Games\\Diablo.exe")));
		QVERIFY(AnsiPath().empty());
	}

	// A letter the code page lacks would name another file, so the path is refused and left as it was
	void aPathWithALetterTheCodePageLacksIsRefused()
	{
		const QString letters = QString::fromUtf8("\xE8\xA1\xA8\xD0\x96\xCE\xA9\xE2\x98\x83");
		std::string ansi;
		if (toAnsiText(letters, ansi))
			QSKIP("The system code page has all the letters");
		AnsiPath path(std::string("C:\\Before"));
		QVERIFY(!AnsiPath::fromUtf8(letters.toUtf8().toStdString(), path));
		QCOMPARE(path.str(), std::string("C:\\Before"));
	}

	// --- The one description of a target ------------------------------------

	// What a SEMPQ for the game has, which finds it through the registry
	void aSupportedGamesTargetIsFoundThroughItsRegistryEntry()
	{
		for (const SupportedGame& game : getSupportedGames())
		{
			for (const GameComponent& component : game.components)
			{
				const PatchTarget target = patchTargetForComponent(game, component);
				QVERIFY(target.useRegistry);
				QCOMPARE(target.registryKey, game.registryKey);
				QCOMPARE(target.registryValue, game.registryValue);
				QVERIFY(!target.valueIsFullPath);
				QCOMPARE(target.spawnFileName, component.fileName);
				QCOMPARE(target.targetFileName, component.targetFileName);
				QCOMPARE(target.shuntCount, component.shuntCount);
				QCOMPARE((target.flags & MPQD_EXTENDED_REDIR) != 0, component.extendedRedir);
				QVERIFY(target.programPath.empty());
				QVERIFY(target.parameters.empty());
			}
		}
	}

	// A SEMPQ is made where the game may not be, so it goes by the launcher's
	// file name alone, and the stub looks for the game on the player's computer
	void aSEMPQsLauncherIsKnownByItsNameAlone()
	{
		QCOMPARE(launcherGameFileName("Diablo II.exe"), std::string("Game.exe"));
		QCOMPARE(launcherGameFileName("C:\\Nowhere\\WARCRAFT III.EXE"), std::string("War3.exe"));
		QCOMPARE(launcherGameFileName("C:\\Nowhere\\Game.exe"), std::string());
		QCOMPARE(launcherGameFileName("Other.exe"), std::string());

		const PatchTarget target = sempqTargetForPath("C:\\Nowhere\\Diablo II.exe");
		QVERIFY(!target.useRegistry);
		QCOMPARE(target.programPath, std::string("C:\\Nowhere\\Diablo II.exe"));
		QCOMPARE(target.targetFileName, std::string("Game.exe"));
	}

	// The game is started in its own folder, so a relative path would be read from there
	void aProgramByARelativePathIsMadeFull()
	{
		const QString game = createFile("rel/StarCraft.exe");
		const QString current = QDir::currentPath();
		QVERIFY(QDir::setCurrent(inTemp("rel")));
		const PatchTarget target = patchTargetForPath("StarCraft.exe");
		QDir::setCurrent(current);
		QCOMPARE(QString::fromLocal8Bit(target.programPath.c_str()), game);
	}

	void aProgramByItsPathIsItsOwnTarget()
	{
		const QString game = createFile("sc/StarCraft.exe");
		const PatchTarget target = patchTargetForPath(game.toLocal8Bit().toStdString());
		QVERIFY(!target.useRegistry);
		QCOMPARE(target.programPath, game.toLocal8Bit().toStdString());
		QCOMPARE(target.targetFileName, std::string());
		QCOMPARE(target.flags, (uint32_t)0);
		QCOMPARE(targetProgramPath(target), game.toLocal8Bit().toStdString());
	}

	// The launcher is started, and the game it starts is patched, as patchTargetForProgram has it
	void aLaunchersTargetIsTheGameBesideIt()
	{
		const QString launcher = createFile("d2/Diablo II.exe");
		const QString game = createFile("d2/Game.exe");
		const PatchTarget target = patchTargetForPath(launcher.toLocal8Bit().toStdString());
		QCOMPARE(target.programPath, launcher.toLocal8Bit().toStdString());
		QCOMPARE(target.targetFileName, std::string("Game.exe"));
		QCOMPARE(QString::fromLocal8Bit(targetProgramPath(target).c_str()), game);
		QCOMPARE(targetProgramPath(target), patchTargetForProgram(launcher.toLocal8Bit().toStdString()));
	}

	void otherProgramsAreTheirOwnPatchTarget()
	{
		createFile("sc/Game.exe");
		const QString game = createFile("sc/StarCraft.exe");
		QCOMPARE(QString::fromLocal8Bit(patchTargetForProgram(game.toLocal8Bit().toStdString()).c_str()), game);
		const QString d2 = createFile("d2/Game.exe");
		QCOMPARE(QString::fromLocal8Bit(patchTargetForProgram(d2.toLocal8Bit().toStdString()).c_str()), d2);
		QCOMPARE(patchTargetForProgram("Other.exe"), std::string("Other.exe"));
		QCOMPARE(patchTargetForProgram(""), std::string());
	}

	void init()
	{
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
		originalDir = QDir::currentPath();
		QVERIFY(QDir::setCurrent(tempDir->path()));
	}

	void cleanup()
	{
		QDir::setCurrent(originalDir);
		tempDir.reset();
	}

	// --- Text for the terminal ------------------------------------------------
	// What's printed is in the system code page, and has to be readable even
	// when the text can't be kept exactly

	void textForTheTerminalKeepsEnglishAsItIs()
	{
		QCOMPARE(bytes(utf8ToAnsiLossy("Plugin 'A': ready\n")), QByteArray("Plugin 'A': ready\n"));
		QCOMPARE(bytes(utf8ToAnsiLossy("")), QByteArray(""));
	}

	void textForTheTerminalIsInTheSystemCodePage()
	{
		const QString text = QString::fromUtf8("Caf\xC3\xA9 \xD0\x96 \xE4\xB8\xAD");
		QCOMPARE(bytes(utf8ToAnsiLossy(text.toUtf8().toStdString())), text.toLocal8Bit());
	}

	// Rather than nothing at all, as the exact conversion gives
	void textForTheTerminalKeepsWhatItCanOfTextItCantHold()
	{
		const std::string text = utf8ToAnsiLossy("before \xE2\x98\x83\xF0\x9F\x98\x80 after");
		QVERIFY2(text.compare(0, 7, "before ") == 0, text.c_str());
		QVERIFY2(text.size() >= 13 && text.compare(text.size() - 6, 6, " after") == 0, text.c_str());

		const std::string invalid = utf8ToAnsiLossy("before \xFF after");
		QVERIFY2(invalid.compare(0, 7, "before ") == 0, invalid.c_str());
		QVERIFY2(invalid.size() >= 13 && invalid.compare(invalid.size() - 6, 6, " after") == 0, invalid.c_str());
	}

	// --- Command line: patch ------------------------------------------------

	void patchGivesForwardSlashPathsBackslashes()
	{
		const QString target = createFile("game/Game.exe");
		const QString mpq = createFile("mods/mod.mpq");
		const QString plugin = createFile("mods/plugin.qdp");

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch",
			"--target", withForwardSlashes(target),
			"--mpq", withForwardSlashes(mpq),
			"--plugin", withForwardSlashes(plugin)}));

		const PatchCommand& cmd = parser.GetPatchCommand();
		QCOMPARE(bytes(cmd.target), ansi(target));
		QCOMPARE(bytes(cmd.mpqs.at(0)), ansi(mpq));
		QCOMPARE(bytes(cmd.plugins.at(0)), ansi(plugin));
	}

	// The game runs from another folder, and the log is written once it has ended
	void patchTakesALogFileForPluginsAndMakesItsPathAbsolute()
	{
		const QString target = createFile("game/Game.exe");
		const QString plugin = createFile("plugin.qdp");

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch", "--target", target, "--plugin", plugin, "--plugin-log", "logs/plugins.log"}));
		QCOMPARE(bytes(parser.GetPatchCommand().pluginLog), ansi(inTemp("logs/plugins.log")));
	}

	void patchKeepsNoLogUnlessAsked()
	{
		const QString target = createFile("game/Game.exe");
		const QString plugin = createFile("plugin.qdp");

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch", "--target", target, "--plugin", plugin}));
		QVERIFY(parser.GetPatchCommand().pluginLog.empty());
	}

	// For plugin authors
	void patchCanWaitForADebugger()
	{
		const QString target = createFile("game/Game.exe");
		const QString plugin = createFile("plugin.qdp");

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch", "--target", target, "--plugin", plugin, "--wait-for-debugger"}));
		QVERIFY(parser.GetPatchCommand().waitForDebugger);
		QVERIFY(patchFlags(parser.GetPatchCommand()) & MPQD_WAIT_FOR_DEBUGGER);
	}

	// The folder's name in the system code page used to be checked as UTF-8,
	// which ended MPQDraft for one with a letter like "å"
	void theDebugLogFolderMayHaveLettersBeyondASCII()
	{
		const QString target = createFile("game/Game.exe");
		const QString mpq = createFile("mod.mpq");
		const QString folder = inTemp(QString::fromUtf8("Bl\xC3\xA5"));
		QVERIFY(QDir().mkpath(folder));
		CommandParser parser;
		QVERIFY2(parseArguments(parser, {"patch", "--target", target, "--mpq", mpq, "--debug-log", folder}), parser.GetMessage().c_str());
		QCOMPARE(QString::fromLocal8Bit(parser.GetDebugLogFolder().c_str()), folder);
	}

	void theDebugLogFolderHasToExist()
	{
		const QString target = createFile("game/Game.exe");
		const QString mpq = createFile("mod.mpq");
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"patch", "--target", target, "--mpq", mpq, "--debug-log", inTemp("missing")}));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains("does not exist"), parser.GetMessage().c_str());
	}

	// The log has everything the user saw, however long a message is
	void aLongMessageIsWrittenWholeToTheLog()
	{
		char szLog[MAX_PATH + 1] = "";
		QVERIFY(QDebugOpenLogFileIn(QDir::toNativeSeparators(tempDir->path()).toLocal8Bit().constData(), "PathTests", szLog, sizeof(szLog)));
		const std::string message = std::string(5000, 'a') + "END";
		cliPrint("%s\n", message.c_str());
		QVERIFY(QDebugCloseLogFile());

		QFile log(QString::fromLocal8Bit(szLog));
		QVERIFY(log.open(QIODevice::ReadOnly));
		const QByteArray text = log.readAll();
		QVERIFY(text.contains("END"));
		QVERIFY(text.count('a') >= 5000);
	}

	// For a user whose game won't patch, to send to whoever helps
	void patchAndSEMPQCanTurnOnTheDebugLog()
	{
		const QString target = createFile("game/Game.exe");
		const QString mpq = createFile("mod.mpq");
		CommandParser parser;
		QVERIFY2(parseArguments(parser, {"patch", "--target", target, "--mpq", mpq, "--debug-log", tempDir->path()}), parser.GetMessage().c_str());
		QCOMPARE(QString::fromLocal8Bit(parser.GetDebugLogFolder().c_str()), QDir::toNativeSeparators(tempDir->path()));

		CommandParser sempq;
		QVERIFY(parseArguments(sempq, {"sempq", "--output", QDir(tempDir->path()).filePath("mod.exe"), "--name", "Mod", "--mpq", mpq,
			"--target", target, "--debug-log", tempDir->path()}));
		QCOMPARE(QString::fromLocal8Bit(sempq.GetDebugLogFolder().c_str()), QDir::toNativeSeparators(tempDir->path()));

		CommandParser without;
		QVERIFY(parseArguments(without, {"patch", "--target", target, "--mpq", mpq}));
		QCOMPARE(without.GetDebugLogFolder(), std::string());
	}

	void patchDoesNotWaitForADebuggerUnlessAsked()
	{
		const QString target = createFile("game/Game.exe");
		const QString plugin = createFile("plugin.qdp");

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch", "--target", target, "--plugin", plugin, "--no-spawning"}));
		QVERIFY(!parser.GetPatchCommand().waitForDebugger);
		QCOMPARE((unsigned long)patchFlags(parser.GetPatchCommand()), (unsigned long)(MPQD_EXTENDED_REDIR | MPQD_NO_SPAWNING));
	}

	// A SEMPQ is for players, who have no debugger
	void aSEMPQCantBeMadeToWaitForADebugger()
	{
		createFile("mod.mpq");
		QStringList arguments({"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", "mod.mpq", "--target", "Game.exe"});

		CommandParser accepted, refused;
		QVERIFY(parseArguments(accepted, arguments));
		arguments << "--wait-for-debugger";
		QVERIFY(!parseArguments(refused, arguments));
	}

	// --- Command line: sempq's extended redirection --------------------------

	// A game from the list keeps its own setting, as Diablo II has it off
	void sempqForAGameUsesTheGamesExtendedRedirection()
	{
		QVERIFY(!sempqExtendedRedirection({"--game", "d2"}));
		QVERIFY(sempqExtendedRedirection({"--game", "sc"}));
	}

	void sempqForAGameTakesExtendedRedirectionFromTheCommandLine()
	{
		QVERIFY(sempqExtendedRedirection({"--game", "d2", "--extended-redir"}));
		QVERIFY(!sempqExtendedRedirection({"--game", "sc", "--no-extended-redir"}));
	}

	void sempqForAProgramHasExtendedRedirectionUnlessTurnedOff()
	{
		QVERIFY(sempqExtendedRedirection({"--target", "Game.exe"}));
		QVERIFY(!sempqExtendedRedirection({"--target", "Game.exe", "--no-extended-redir"}));
	}

	void patchMakesRelativePathsAbsolute()
	{
		const QString target = createFile("game/Game.exe");
		const QString mpq = createFile("mod.mpq");
		const QString plugin = createFile("plugin.qdp");

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch", "--target", "game\\Game.exe", "--mpq", "mod.mpq", "--plugin", "plugin.qdp"}));

		const PatchCommand& cmd = parser.GetPatchCommand();
		QCOMPARE(bytes(cmd.target), ansi(target));
		QCOMPARE(bytes(cmd.mpqs.at(0)), ansi(mpq));
		QCOMPARE(bytes(cmd.plugins.at(0)), ansi(plugin));
	}

	void patchConvertsPathsToTheSystemCodePage()
	{
		const QString name = usableName();
		if (name.isEmpty())
			QSKIP("No test characters for this code page");

		const QString target = createFile(name + "/Game.exe");
		const QString mpq = createFile(name + "/" + name + ".mpq");
		const QString plugin = createFile(name + "/" + name + ".qdp");

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch", "--target", target, "--mpq", mpq, "--plugin", plugin}));

		const PatchCommand& cmd = parser.GetPatchCommand();
		QCOMPARE(bytes(cmd.target), ansi(target));
		QCOMPARE(bytes(cmd.mpqs.at(0)), ansi(mpq));
		QCOMPARE(bytes(cmd.plugins.at(0)), ansi(plugin));
	}

	// Settings are UTF-8, and checked once the plugins are loaded
	void pluginOptionsAreKeptAsGiven()
	{
		const QString target = createFile("game/Game.exe");
		const QString plugin = createFile("plugin.qdp");

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch", "--target", target, "--plugin", plugin,
			"--plugin-option", QString::fromUtf8("player=Caf\xC3\xA9"), "--plugin-option", "org.example.x:mod_file=mods/mod.mpq"}));
		const PatchCommand& cmd = parser.GetPatchCommand();
		QCOMPARE((int)cmd.pluginOptions.size(), 2);
		QCOMPARE(bytes(cmd.pluginOptions[0]), QByteArray("player=Caf\xC3\xA9"));
		QCOMPARE(bytes(cmd.pluginOptions[1]), QByteArray("org.example.x:mod_file=mods/mod.mpq"));
	}

	// They're only read once the plugins are loaded, so without a plugin they were ignored
	void pluginOptionsWithoutAPluginAreRefused()
	{
		const QString target = createFile("game/Game.exe");
		const QString mpq = createFile("mod.mpq");

		CommandParser patch;
		QVERIFY(!parseArguments(patch, {"patch", "--target", target, "--mpq", mpq, "--plugin-option", "fast=yes"}));
		QVERIFY2(QString::fromStdString(patch.GetMessage()).contains("--plugin-option"), patch.GetMessage().c_str());

		CommandParser sempq;
		QVERIFY(!parseArguments(sempq, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", mpq,
			"--target", "Game.exe", "--plugin-option", "fast=yes"}));
		QVERIFY2(QString::fromStdString(sempq.GetMessage()).contains("--plugin-option"), sempq.GetMessage().c_str());
	}

	// A SEMPQ has room for so much of its target, parameters and registry entry
	void sempqRefusesParametersTooLongForIt()
	{
		const QString mpq = createFile("mod.mpq");
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", mpq,
			"--target", "Game.exe", "--params", QString(1000, 'x')}));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains("--params"), parser.GetMessage().c_str());

		CommandParser shorter;
		QVERIFY2(parseArguments(shorter, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", mpq,
			"--target", "Game.exe", "--params", QString(800, 'x')}), shorter.GetMessage().c_str());
	}

	void patchConvertsParametersWithoutChangingSlashes()
	{
		const QString name = usableName();
		if (name.isEmpty())
			QSKIP("No test characters for this code page");

		const QString parameters = "/mode " + name;

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch", "--target", createFile("Game.exe"), "--mpq", createFile("mod.mpq"),
			"--params", parameters}));

		QCOMPARE(bytes(parser.GetPatchCommand().parameters), ansi(parameters));
	}

	void patchRejectsCharactersTheCodePageLacks()
	{
		const QString name = unusableName();
		if (name.isEmpty())
			QSKIP("No test characters for this code page");

		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"patch", "--target", createFile("Game.exe"), "--mpq", createFile(name + ".mpq")}));
		QVERIFY(QString::fromStdString(parser.GetMessage()).contains("language settings"));
	}

	void patchRejectsBestFitSubstitutions()
	{
		if (GetACP() != 1252)
			QSKIP("This substitution is specific to code page 1252");

		// Code page 1252 would turn a-macron into a plain "a", naming the other file
		const QString lookalike = QString::fromWCharArray(L"\u0101.mpq");
		createFile("a.mpq");

		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"patch", "--target", createFile("Game.exe"), "--mpq", createFile(lookalike)}));
		QVERIFY(QString::fromStdString(parser.GetMessage()).contains("language settings"));
	}

	void patchRejectsMissingFilesAndFolders()
	{
		const QString target = createFile("Game.exe");
		const QString folder = inTemp("folder");
		QVERIFY(QDir().mkpath(folder));

		CommandParser missing;
		QVERIFY(!parseArguments(missing, {"patch", "--target", target, "--mpq", inTemp("missing.mpq")}));
		QVERIFY(QString::fromStdString(missing.GetMessage()).contains("does not exist"));

		CommandParser isFolder;
		QVERIFY(!parseArguments(isFolder, {"patch", "--target", target, "--mpq", folder}));
		QVERIFY(QString::fromStdString(isFolder.GetMessage()).contains("directory"));
	}

	// --- Command line: sempq ------------------------------------------------

	void sempqMakesItsFilesAbsoluteWithBackslashes()
	{
		createFile("mod.mpq");
		createFile("plugin.qdp");
		createFile("icon.ico");

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"sempq", "--output", "out/mod.exe", "--name", "Mod", "--mpq", "mod.mpq",
			"--plugin", "plugin.qdp", "--icon", "icon.ico", "--target", "Game.exe"}));

		const SEMPQCommand& cmd = parser.GetSEMPQCommand();
		QCOMPARE(bytes(cmd.outputPath), ansi(inTemp("out/mod.exe")));
		QCOMPARE(bytes(cmd.mpqPath), ansi(inTemp("mod.mpq")));
		QCOMPARE(bytes(cmd.plugins.at(0)), ansi(inTemp("plugin.qdp")));
		QCOMPARE(bytes(cmd.iconPath), ansi(inTemp("icon.ico")));
	}

	void sempqTakesPluginOptions()
	{
		createFile("plugin.qdp");

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--plugin", "plugin.qdp",
			"--target", "Game.exe", "--plugin-option", "fast=yes"}));
		QCOMPARE((int)parser.GetSEMPQCommand().pluginOptions.size(), 1);
		QCOMPARE(bytes(parser.GetSEMPQCommand().pluginOptions[0]), QByteArray("fast=yes"));
	}

	void sempqTargetGetsBackslashesButStaysAsWritten()
	{
		CommandParser parser;
		QVERIFY(parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", createFile("mod.mpq"),
			"--target", "game/Game.exe"}));

		QCOMPARE(bytes(parser.GetSEMPQCommand().targetPath), QByteArray("game\\Game.exe"));
	}

	void sempqRegistryFileNamesGetBackslashes()
	{
		CommandParser parser;
		QVERIFY(parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", createFile("mod.mpq"),
			"--reg-key", "Software\\Game", "--reg-value", "Path",
			"--exe-file", "bin/Launcher.exe", "--target-file", "bin/Game.exe"}));

		const SEMPQCommand& cmd = parser.GetSEMPQCommand();
		QCOMPARE(bytes(cmd.exeFileName), QByteArray("bin\\Launcher.exe"));
		QCOMPARE(bytes(cmd.targetFileName), QByteArray("bin\\Game.exe"));
	}

	void sempqConvertsTextWithoutChangingSlashes()
	{
		const QString name = usableName();
		if (name.isEmpty())
			QSKIP("No test characters for this code page");

		// A forward slash is a legal character in a registry key name
		const QString registryKey = "Software\\" + name + "/Game";
		const QString registryValue = "Path " + name;
		const QString sempqName = "Mod/" + name;
		const QString parameters = "/mode " + name;

		CommandParser parser;
		QVERIFY(parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", sempqName, "--mpq", createFile("mod.mpq"),
			"--reg-key", registryKey, "--reg-value", registryValue, "--exe-file", "Game.exe", "--target-file", "Game.exe",
			"--params", parameters}));

		const SEMPQCommand& cmd = parser.GetSEMPQCommand();
		QCOMPARE(bytes(cmd.sempqName), ansi(sempqName));
		QCOMPARE(bytes(cmd.registryKey), ansi(registryKey));
		QCOMPARE(bytes(cmd.registryValue), ansi(registryValue));
		QCOMPARE(bytes(cmd.parameters), ansi(parameters));
	}

	void sempqRejectsCharactersTheCodePageLacks()
	{
		const QString name = unusableName();
		if (name.isEmpty())
			QSKIP("No test characters for this code page");

		const QString mpq = createFile("mod.mpq");
		const QStringList valid = {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", mpq, "--target", "Game.exe"};

		const QList<QStringList> invalid = {
			{"sempq", "--output", name + ".exe", "--name", "Mod", "--mpq", mpq, "--target", "Game.exe"},
			{"sempq", "--output", "mod.exe", "--name", name, "--mpq", mpq, "--target", "Game.exe"},
			{"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", mpq, "--target", "Game.exe", "--params", name},
			{"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", mpq, "--target", name + ".exe"},
		};

		CommandParser control;
		QVERIFY(parseArguments(control, valid));

		for (const QStringList& arguments : invalid)
		{
			CommandParser parser;
			QVERIFY2(!parseArguments(parser, arguments), qPrintable(arguments.join(' ')));
			QVERIFY(QString::fromStdString(parser.GetMessage()).contains("language settings"));
		}
	}

	// --- GUI conversions ----------------------------------------------------

	void guiPathGetsBackslashes()
	{
		std::string result;
		QVERIFY(toAnsiPath("C:/Games/StarCraft/StarCraft.exe", result));
		QCOMPARE(bytes(result), QByteArray("C:\\Games\\StarCraft\\StarCraft.exe"));
	}

	void guiPathIsTrimmed()
	{
		std::string result;
		QVERIFY(toAnsiPath("  C:/a b/mod.mpq ", result));
		QCOMPARE(bytes(result), QByteArray("C:\\a b\\mod.mpq"));
	}

	void guiPathConvertsToTheSystemCodePage()
	{
		const QString name = usableName();
		if (name.isEmpty())
			QSKIP("No test characters for this code page");

		std::string result;
		QVERIFY(toAnsiPath("C:/" + name + "/" + name + ".mpq", result));
		QCOMPARE(bytes(result), ansi("C:\\" + name + "\\" + name + ".mpq"));
	}

	void guiTextKeepsSlashesAndSpaces()
	{
		const QString name = usableName();
		if (name.isEmpty())
			QSKIP("No test characters for this code page");

		const QString text = " /mode " + name + " ";
		std::string result;
		QVERIFY(toAnsiText(text, result));
		QCOMPARE(bytes(result), ansi(text));
	}

	void guiRejectsCharactersTheCodePageLacks()
	{
		const QString name = unusableName();
		if (name.isEmpty())
			QSKIP("No test characters for this code page");

		std::string result;
		QVERIFY(!toAnsiPath("C:/" + name + ".mpq", result));
		QVERIFY(!toAnsiText(name, result));
	}

	void guiRejectsBestFitSubstitutions()
	{
		if (GetACP() != 1252)
			QSKIP("This substitution is specific to code page 1252");

		std::string result;
		QVERIFY(!toAnsiPath("C:/" + QString::fromWCharArray(L"\u0101.mpq"), result));
	}

	void guiAcceptsEmptyText()
	{
		std::string result = "previous";
		QVERIFY(toAnsiText("", result));
		QVERIFY(result.empty());
		QVERIFY(toAnsiPath("", result));
		QVERIFY(result.empty());
	}

	void fromAnsiReversesTheConversion()
	{
		const QString name = usableName();
		if (name.isEmpty())
			QSKIP("No test characters for this code page");

		QCOMPARE(fromAnsi(ansi(name).toStdString()), name);
	}

	void unsupportedTextMessageNamesTheText()
	{
		QVERIFY(unsupportedTextMessage("mod.mpq").contains("mod.mpq"));
	}

	// --- Game detection -----------------------------------------------------

	void gameDetectionFindsGamesInNonAsciiFolders()
	{
		const QString name = usableName();
		if (name.isEmpty())
			QSKIP("No test characters for this code page");

		const QString gameFile = createFile(name + "/Game.exe");
		const std::wstring folder = inTemp(name).toStdWString();
		const std::wstring subKey = L"Software\\MPQDraftTests";

		HKEY hKey;
		QCOMPARE(RegCreateKeyExW(HKEY_CURRENT_USER, subKey.c_str(), 0, NULL, 0, KEY_WRITE, NULL, &hKey, NULL),
			(LONG)ERROR_SUCCESS);
		RegSetValueExW(hKey, L"Path", 0, REG_SZ, (const BYTE*)folder.c_str(),
			(DWORD)((folder.length() + 1) * sizeof(wchar_t)));
		RegCloseKey(hKey);

		const std::string found = locateComponent("Software\\MPQDraftTests", "Path", "Game.exe");
		const std::string missing = locateComponent("Software\\MPQDraftTests", "Path", "Missing.exe");

		RegDeleteKeyW(HKEY_CURRENT_USER, subKey.c_str());

		// Game detection's results go to the GUI as UTF-8
		QCOMPARE(QString::fromStdString(found), gameFile);
		QVERIFY(missing.empty());
	}

	// Sets a value under a key of this run's own, as other runs may be going at
	// the same time, and returns the key's name
	static std::string setTestRegistryValue(DWORD dwType, const void* lpData, DWORD cbData)
	{
		const std::string key = "Software\\MPQDraftTests" + std::to_string(GetCurrentProcessId());
		HKEY hKey;
		if (RegCreateKeyExA(HKEY_CURRENT_USER, key.c_str(), 0, NULL, 0, KEY_WRITE, NULL, &hKey, NULL) != ERROR_SUCCESS)
			qFatal("Could not create a test registry key");
		RegSetValueExW(hKey, L"Path", 0, dwType, (const BYTE*)lpData, cbData);
		RegCloseKey(hKey);
		return key;
	}

	// Registry values don't have to end in a null
	void gameDetectionReadsAFolderWithoutAnEndingNull()
	{
		const QString gameFile = createFile("unended/Game.exe");
		const std::wstring folder = inTemp("unended").toStdWString();
		const std::string key = setTestRegistryValue(REG_SZ, folder.c_str(), (DWORD)(folder.length() * sizeof(wchar_t)));

		const std::string found = locateComponent(key, "Path", "Game.exe");
		RegDeleteKeyA(HKEY_CURRENT_USER, key.c_str());

		QCOMPARE(QString::fromStdString(found), gameFile);
	}

	// A number isn't a folder, even if its bytes happen to read as one
	void gameDetectionIgnoresAValueThatIsNotText()
	{
		createFile("A/Game.exe");
		const std::wstring folder = inTemp("A").toStdWString();
		const std::string key = setTestRegistryValue(REG_BINARY, folder.c_str(), (DWORD)((folder.length() + 1) * sizeof(wchar_t)));

		const std::string found = locateComponent(key, "Path", "Game.exe");
		RegDeleteKeyA(HKEY_CURRENT_USER, key.c_str());

		QVERIFY2(found.empty(), found.c_str());
	}

	// The patch wizard starts the game itself, so the game's own restart
	// can't be relied on. The shunt counts in the game table are for SEMPQs.
	void supportedGamesArePatchedWithoutShunting()
	{
		for (const SupportedGame& game : getSupportedGames())
		{
			for (const GameComponent& component : game.components)
			{
				const ApplicationData app = supportedGameApplication(game, component, "C:\\Game\\Game.exe");
				QCOMPARE(app.target.shuntCount, 0);
				QCOMPARE((app.target.flags & MPQD_EXTENDED_REDIR) != 0, component.extendedRedir);
				QCOMPARE(app.target.programPath, std::string("C:\\Game\\Game.exe"));
				QVERIFY(!app.target.useRegistry);
			}
		}
	}

	// It's asked for in loops inside loops, so it's built once
	void theGamesAreBuiltOnce()
	{
		QCOMPARE(&getSupportedGames(), &getSupportedGames());
	}

	// Diablo 1.09 restarts itself, but 1.00 doesn't, and with 0 both are
	// patched. The table value is what a SEMPQ for Diablo uses.
	void diabloIsntShuntedInSEMPQs()
	{
		const std::vector<SupportedGame> games = getSupportedGames();
		QCOMPARE(games[0].gameName, std::string("Diablo"));
		QCOMPARE(games[0].components[0].shuntCount, 0);
	}

	// --- Extended redirection -----------------------------------------------

	void extendedRedirectionIsOffForCustomTargets()
	{
		QCOMPARE(defaultExtendedRedir(nullptr), false);
	}

	void extendedRedirectionFollowsTheGameTable()
	{
		for (const SupportedGame& game : getSupportedGames())
		{
			for (const GameComponent& component : game.components)
				QCOMPARE(defaultExtendedRedir(&component), component.extendedRedir);
		}
	}

	// --- Icons of remembered applications ------------------------------------

	static const ApplicationEntry* entryNamed(const std::vector<ApplicationEntry>& entries, const std::string& name)
	{
		for (const ApplicationEntry& entry : entries)
		{
			if (entry.data.displayText == name)
				return &entry;
		}
		return nullptr;
	}

	static ApplicationData remembered(const std::string& name, const std::string& iconPath)
	{
		ApplicationData app;
		app.displayText = name;
		app.target.programPath = "C:\\Games\\Game.exe";
		app.iconPath = iconPath;
		return app;
	}

	// Saving a supported game's settings without an icon keeps the game's icon,
	// whether the game is installed or not
	void aRememberedSupportedGameWithoutAnIconHasTheGamesIcon_data()
	{
		QTest::addColumn<bool>("installed");
		QTest::newRow("installed") << true;
		QTest::newRow("not installed") << false;
	}

	void aRememberedSupportedGameWithoutAnIconHasTheGamesIcon()
	{
		QFETCH(bool, installed);
		const std::vector<SupportedGame> games = getSupportedGames();
		const SupportedGame& game = games[0];
		QCOMPARE(game.components.size(), (size_t)1);  // Named after the game alone
		QVERIFY(!game.components[0].iconName.empty());

		std::vector<const SupportedGame*> installedGames;
		if (installed)
			installedGames.push_back(&game);
		const std::vector<ApplicationEntry> entries = buildApplicationList(installedGames, {remembered(game.gameName, "")});

		const ApplicationEntry* entry = entryNamed(entries, game.gameName);
		QVERIFY(entry);
		QVERIFY(entry->isOverridden);
		QCOMPARE(entry->data.iconName, game.components[0].iconName);
		QCOMPARE(entry->data.iconPath, std::string());
	}

	// The table names the icons, and the GUI knows where it keeps them
	void theGameTableNamesIconsRatherThanGivingResourcePaths()
	{
		for (const SupportedGame& game : getSupportedGames())
		{
			QVERIFY(!game.iconName.empty());
			QVERIFY2(game.iconName.find(':') == std::string::npos && game.iconName.find(".ico") == std::string::npos, game.iconName.c_str());
			for (const GameComponent& component : game.components)
			{
				QVERIFY(!component.iconName.empty());
				QVERIFY2(component.iconName.find(':') == std::string::npos && component.iconName.find(".ico") == std::string::npos, component.iconName.c_str());
			}
		}
	}

	void aRememberedSupportedGameKeepsItsOwnIcon()
	{
		const std::vector<SupportedGame> games = getSupportedGames();
		const std::vector<ApplicationEntry> entries = buildApplicationList({&games[0]}, {remembered(games[0].gameName, "C:\\Mine.ico")});

		const ApplicationEntry* entry = entryNamed(entries, games[0].gameName);
		QVERIFY(entry);
		QCOMPARE(entry->data.iconPath, std::string("C:\\Mine.ico"));
	}

	void aRememberedApplicationWithoutAnIconHasNone()
	{
		const std::vector<ApplicationEntry> entries = buildApplicationList({}, {remembered("My Own Game", "")});

		const ApplicationEntry* entry = entryNamed(entries, "My Own Game");
		QVERIFY(entry);
		QVERIFY(!entry->isSupportedGame);
		QCOMPARE(entry->data.iconPath, std::string());
		QCOMPARE(entry->data.iconName, std::string());
	}
};

QTEST_GUILESS_MAIN(PathTests)
#include "tst_paths.moc"
