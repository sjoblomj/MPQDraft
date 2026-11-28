/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_launch.cpp : Tests that long paths and parameters are either handled or
// rejected, and can't overflow the buffers used to start a game.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstring>
#include <string>
#include "tests/testhelpers.h"
#include "core/LaunchPaths.h"
#include "core/PatchLimits.h"
#include "core/PatcherApi.h"
#include "sempq/SEMPQCreator.h"
#include "tests/testbinaries.h"

// A path of exactly this many bytes
static std::string pathOfLength(size_t length)
{
	std::string path = "C:\\";
	path.resize(length, 'x');
	return path;
}

class LaunchTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;
	HMODULE hPatcherDLL = NULL;

	// A path too long to use, whose folders don't need to exist
	QString tooLongPath() const
	{
		return QString::fromStdString(pathOfLength(MAX_PATH + 40));
	}

	QString createFile(const QString& name) const
	{
		const QString path = QDir::toNativeSeparators(tempDir->path() + "/" + name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test file");
		file.write("x");
		return path;
	}

	void verifyTooLong(const QStringList& arguments)
	{
		CommandParser parser;
		QVERIFY2(!parseArguments(parser, arguments), qPrintable(arguments.join(' ').left(60)));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains("too long"), parser.GetMessage().substr(0, 200).c_str());
	}

	SEMPQCreationParams validSempqParams() const
	{
		SEMPQCreationParams params;
		params.outputPath = QDir::toNativeSeparators(tempDir->path() + "/mod.exe").toStdString();
		params.sempqName = "Mod";
		params.target.useRegistry = false;
		params.target.valueIsFullPath = false;
		params.target.programPath = "C:\\Game.exe";
		params.target.shuntCount = 0;
		params.target.flags = 0;
		return params;
	}

	void verifySempqRejected(const SEMPQCreationParams& params)
	{
		SEMPQCreator creator(testSEMPQBinaries());
		CoreMessage errorMessage;
		QVERIFY(!creator.createSEMPQ(params, nullptr, nullptr, errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("too long"), errorMessage.text().c_str());
		QVERIFY(!QFile::exists(QString::fromStdString(params.outputPath)));
	}

	BOOL callPatcher(const std::string& target, const std::string& mpq) const
	{
		MPQDraftPatchPtr patcher = (MPQDraftPatchPtr)GetProcAddress(hPatcherDLL, "MPQDraftPatch");
		if (!patcher)
			qFatal("MPQDraftPatch not found");

		LPCSTR mpqs[] = { mpq.c_str() };
		const std::string directory = QDir::toNativeSeparators(tempDir->path()).toStdString();

		MPQDRAFTPATCHREQUEST request = {};
		request.cbSize = sizeof(request);
		request.lpszProgramPath = target.c_str();
		request.lpszStartFolder = directory.c_str();
		request.nMPQs = 1;
		request.lplpszMPQs = mpqs;

		SetLastError(0);
		return patcher(&request);
	}

private slots:
	void initTestCase()
	{
		const QString path = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/MPQDraftDLL.dll");
		hPatcherDLL = LoadLibraryA(path.toLocal8Bit().constData());
		QVERIFY2(hPatcherDLL, "Could not load the patcher DLL");
	}

	void init()
	{
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
	}

	void cleanup()
	{
		tempDir.reset();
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

	// --- Command lines ------------------------------------------------------

	void commandLineQuotesTheTarget()
	{
		QCOMPARE(buildCommandLine("C:\\a b\\Game.exe", "-window"), std::string("\"C:\\a b\\Game.exe\" -window"));
	}

	// The old buffers were 261 and 520 bytes, and wsprintf stops at 1024 characters
	void commandLineKeepsLongParameters()
	{
		const std::string parameters(5000, 'p');
		const std::string commandLine = buildCommandLine("C:\\Game.exe", parameters);
		QCOMPARE(commandLine, "\"C:\\Game.exe\" " + parameters);
	}

	// --- Folders ------------------------------------------------------------

	// A SEMPQ's relative target is taken from the SEMPQ's folder
	void aRelativePathIsTakenFromTheFolder()
	{
		QCOMPARE(pathFromFolder("Game.exe", "C:\\Games\\SC"), std::string("C:\\Games\\SC\\Game.exe"));
		QCOMPARE(pathFromFolder("..\\SC\\Game.exe", "C:\\Games\\Mods"), std::string("C:\\Games\\SC\\Game.exe"));
		QCOMPARE(pathFromFolder(".\\Game.exe", "C:\\Games\\SC\\"), std::string("C:\\Games\\SC\\Game.exe"));
		QCOMPARE(pathFromFolder("", "C:\\Games\\SC"), std::string("C:\\Games\\SC"));
	}

	// On code page 932, the second byte of a letter such as 表 (0x95 0x5C) is a backslash
	void aFolderEndingInADoubleByteLetterIsKeptWhole()
	{
		const std::string folder = "C:\\Games\\\x95\x5C";
		QCOMPARE(QByteArray(pathFromFolder("Game.exe", folder, 932).c_str()), QByteArray((folder + "\\Game.exe").c_str()));
		QCOMPARE(QByteArray(pathFromFolder("", folder, 932).c_str()), QByteArray(folder.c_str()));
		QCOMPARE(QByteArray(pathFromFolder("Game.exe", folder + "\\", 932).c_str()), QByteArray((folder + "\\Game.exe").c_str()));
	}

	void aFullPathIsKept()
	{
		QCOMPARE(pathFromFolder("D:\\SC\\Game.exe", "C:\\Games"), std::string("D:\\SC\\Game.exe"));
		QCOMPARE(pathFromFolder("\\\\server\\SC\\Game.exe", "C:\\Games"), std::string("\\\\server\\SC\\Game.exe"));
	}

	void parentDirectoryRemovesTheFileName()
	{
		QCOMPARE(parentDirectory("C:\\Games\\SC\\Game.exe"), std::string("C:\\Games\\SC"));
	}

	void parentDirectoryHandlesPathsWithoutAFolder()
	{
		QCOMPARE(parentDirectory("Game.exe"), std::string());
	}

	void parentDirectoryHandlesPathsOfAnyLength()
	{
		const std::string folder = pathOfLength(MAX_PATH + 100);
		QCOMPARE(parentDirectory(folder + "\\Game.exe"), folder);
	}

	// The second byte of this character is 0x5C, a backslash, so a plain search would stop inside it
	void parentDirectoryUnderstandsMultiByteCharacters()
	{
		if (GetACP() != 932)
			QSKIP("This character is specific to code page 932");

		const std::string folder = "C:\\\x95\x5C";
		QCOMPARE(parentDirectory(folder + "\\Game.exe"), folder);
		QCOMPARE(parentDirectory("C:\\\x95\x5C"), std::string("C:\\"));
	}

	void parentDirectoryKeepsTheRootOfADrive()
	{
		QCOMPARE(parentDirectory("C:\\Game.exe"), std::string("C:\\"));
	}

	// --- Path lengths -------------------------------------------------------

	void pathLengthLimitIsMaxPath()
	{
		QVERIFY(isPathShortEnough(pathOfLength(MAX_PATH - 1)));
		QVERIFY(!isPathShortEnough(pathOfLength(MAX_PATH)));
	}

	// --- Joining paths ------------------------------------------------------

	void joinAddsABackslash()
	{
		char out[MAX_PATH + 1];
		QVERIFY(joinPath("C:\\Games", "Game.exe", out, sizeof(out)));
		QCOMPARE(QByteArray(out), QByteArray("C:\\Games\\Game.exe"));
	}

	void joinKeepsAnExistingBackslash()
	{
		char out[MAX_PATH + 1];
		QVERIFY(joinPath("C:\\Games\\", "Game.exe", out, sizeof(out)));
		QCOMPARE(QByteArray(out), QByteArray("C:\\Games\\Game.exe"));
	}

	void joinWithoutFileNameCopiesTheFolder()
	{
		char out[MAX_PATH + 1];
		QVERIFY(joinPath("C:\\Games\\Game.exe", NULL, out, sizeof(out)));
		QCOMPARE(QByteArray(out), QByteArray("C:\\Games\\Game.exe"));
	}

	void joinUnderstandsMultiByteCharacters()
	{
		if (GetACP() != 932)
			QSKIP("This character is specific to code page 932");

		// The folder's last byte is 0x5C, but it isn't a backslash
		char out[MAX_PATH + 1];
		QVERIFY(joinPath("C:\\\x95\x5C", "Game.exe", out, sizeof(out)));
		QCOMPARE(QByteArray(out), QByteArray("C:\\\x95\x5C\\Game.exe"));
	}

	void joinRejectsResultsThatDoNotFitAndLeavesTheBufferAlone()
	{
		const std::string folder = pathOfLength(250);
		const std::string longName(100, 'n');

		char out[MAX_PATH + 1];
		memset(out, 'k', sizeof(out));
		QVERIFY(!joinPath(folder.c_str(), longName.c_str(), out, sizeof(out)));
		QCOMPARE(out[0], 'k');

		const std::string longFolder = pathOfLength(MAX_PATH + 100);
		QVERIFY(!joinPath(longFolder.c_str(), "Game.exe", out, sizeof(out)));
		QVERIFY(!joinPath(longFolder.c_str(), NULL, out, sizeof(out)));
		QCOMPARE(out[0], 'k');
	}

	void joinRespectsASmallBuffer()
	{
		char out[16];
		memset(out, 'k', sizeof(out));
		QVERIFY(!joinPath("C:\\Games", "LongGameName.exe", out, sizeof(out)));
		QCOMPARE(out[0], 'k');
		QVERIFY(joinPath("C:\\G", "G.exe", out, sizeof(out)));
		QCOMPARE(QByteArray(out), QByteArray("C:\\G\\G.exe"));
	}

	// --- Command line options -----------------------------------------------

	void patchRejectsPathsThatAreTooLong()
	{
		const QString target = createFile("Game.exe");
		const QString mpq = createFile("mod.mpq");

		verifyTooLong({"patch", "--target", tooLongPath(), "--mpq", mpq});
		verifyTooLong({"patch", "--target", target, "--mpq", tooLongPath()});
		verifyTooLong({"patch", "--target", target, "--plugin", tooLongPath()});
	}

	void sempqRejectsPathsThatAreTooLong()
	{
		const QString mpq = createFile("mod.mpq");

		verifyTooLong({"sempq", "--output", tooLongPath(), "--name", "Mod", "--mpq", mpq, "--target", "Game.exe"});
		verifyTooLong({"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", tooLongPath(), "--target", "Game.exe"});
		verifyTooLong({"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", mpq, "--target", tooLongPath()});
		verifyTooLong({"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", mpq, "--icon", tooLongPath(), "--target", "Game.exe"});
	}

	// Diablo restarts itself once, so its shunt count is 1
	void sempqGameUsesItsOwnShuntCount()
	{
		CommandParser parser;
		QVERIFY(parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", createFile("mod.mpq"),
			"--game", "diablo"}));

		QCOMPARE(parser.GetSEMPQCommand().shuntCount, 1);
	}

	void sempqGameKeepsAGivenShuntCount()
	{
		const QString mpq = createFile("mod.mpq");

		CommandParser zero;
		QVERIFY(parseArguments(zero, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", mpq,
			"--game", "diablo", "--shunt-count", "0"}));
		QCOMPARE(zero.GetSEMPQCommand().shuntCount, 0);

		CommandParser two;
		QVERIFY(parseArguments(two, {"sempq", "--output", "mod.exe", "--name", "Mod", "--mpq", mpq,
			"--game", "diablo", "--shunt-count", "2"}));
		QCOMPARE(two.GetSEMPQCommand().shuntCount, 2);
	}

	// Each character takes two bytes here, so this fits in characters but not in the buffers
	void lengthIsMeasuredInBytes()
	{
		if (GetACP() != 932)
			QSKIP("This character is specific to code page 932");

		const QString path = "C:\\" + QString(150, QChar(0x8868));
		verifyTooLong({"sempq", "--output", path, "--name", "Mod", "--mpq", createFile("mod.mpq"), "--target", "Game.exe"});
	}

	// --- A SEMPQ's file name ------------------------------------------------
	// A SEMPQ is a program, and Windows only runs it if its name ends in .exe

	void programNamesEndInExe_data()
	{
		QTest::addColumn<QString>("path");
		QTest::addColumn<bool>("isProgramName");

		QTest::newRow("exe") << "C:\\Mods\\mod.exe" << true;
		QTest::newRow("upper case") << "MOD.EXE" << true;
		QTest::newRow("dots in the name") << "my.mod.v2.exe" << true;
		QTest::newRow("no extension") << "C:\\Mods\\mod" << false;
		QTest::newRow("another extension") << "mod.mpq" << false;
		QTest::newRow("exe before another") << "mod.exe.bak" << false;
		QTest::newRow("a dot in a folder only") << "C:\\my.exe\\mod" << false;
		QTest::newRow("a dot in a folder only, forward slash") << "C:/my.exe/mod" << false;
		QTest::newRow("nothing before the extension") << "C:\\Mods\\.exe" << false;
		QTest::newRow("empty") << "" << false;
	}

	void programNamesEndInExe()
	{
		QFETCH(QString, path);
		QFETCH(bool, isProgramName);
		QCOMPARE(hasExeExtension(path.toStdString()), isProgramName);
	}

	void sempqRejectsAnOutputThatWindowsWouldNotRun()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"sempq", "--output", "mod", "--name", "Mod", "--mpq", createFile("mod.mpq"), "--target", "Game.exe"}));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains(".exe"), parser.GetMessage().c_str());
	}

	void sempqAcceptsAnOutputEndingInExe()
	{
		CommandParser parser;
		QVERIFY2(parseArguments(parser, {"sempq", "--output", "Mod.EXE", "--name", "Mod", "--mpq", createFile("mod.mpq"), "--target", "Game.exe"}),
			parser.GetMessage().c_str());
	}

	void sempqCreatorRejectsAnOutputThatWindowsWouldNotRun()
	{
		SEMPQCreationParams params = validSempqParams();
		params.outputPath = QDir::toNativeSeparators(tempDir->path() + "/mod").toStdString();

		SEMPQCreator creator(testSEMPQBinaries());
		CoreMessage errorMessage;
		QVERIFY(!creator.createSEMPQ(params, nullptr, nullptr, errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains(".exe"), errorMessage.text().c_str());
		QVERIFY(!QFile::exists(QString::fromStdString(params.outputPath)));
	}

	// --- SEMPQ creation -----------------------------------------------------

	void sempqCreatorRejectsPathsThatAreTooLong()
	{
		const std::string tooLong = pathOfLength(MAX_PATH + 40);

		SEMPQCreationParams program = validSempqParams();
		program.target.programPath = tooLong;
		verifySempqRejected(program);

		SEMPQCreationParams mpq = validSempqParams();
		mpq.mpqPath = tooLong;
		verifySempqRejected(mpq);

		SEMPQCreationParams icon = validSempqParams();
		icon.iconPath = tooLong;
		verifySempqRejected(icon);
	}

	// --- The patcher --------------------------------------------------------

	// A long path would otherwise be cut short, and name a different file
	void patcherRejectsPathsThatAreTooLong()
	{
		const std::string target = QDir::toNativeSeparators(tempDir->path() + "/Missing.exe").toStdString();
		const std::string tooLong = pathOfLength(MAX_PATH + 40);

		QVERIFY(!callPatcher(tooLong, "C:\\mod.mpq"));
		QCOMPARE(GetLastError(), (DWORD)ERROR_INVALID_PARAMETER);

		QVERIFY(!callPatcher(target, tooLong));
		QCOMPARE(GetLastError(), (DWORD)ERROR_INVALID_PARAMETER);

		// Shows that these fail because of the paths, not the missing target
		QVERIFY(!callPatcher(target, "C:\\mod.mpq"));
		QVERIFY(GetLastError() != ERROR_INVALID_PARAMETER);
	}

	void pathCheckFindsLongPaths()
	{
		const std::string tooLong = pathOfLength(MAX_PATH + 40);
		LPCSTR good[] = { "C:\\mod.mpq" };
		LPCSTR bad[] = { "C:\\mod.mpq", tooLong.c_str() };

		QCOMPARE(checkPatchPaths("C:\\Game.exe", 1, good), (const char*)NULL);
		QVERIFY(checkPatchPaths(tooLong.c_str(), 1, good) != NULL);
		QVERIFY(checkPatchPaths("C:\\Game.exe", 2, bad) != NULL);
	}
};

QTEST_GUILESS_MAIN(LaunchTests)
#include "tst_launch.moc"
