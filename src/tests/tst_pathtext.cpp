/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_pathtext.cpp : Tests the operations on paths and file names in
// core/PathText.h and core/CodePageText.h, a character at a time in the code
// page each is given, on every system.
//
// On code page 932, for Japanese, the second byte of 表 (0x95 0x5C) is a
// backslash, and the second byte of ア (0x83 0x41) is an 'A'. Neither is what
// it looks like. Non-ASCII text is written as escapes, as compilers differ in
// how they read source files.

#include <QtTest>
#include <string>
#include "core/CodePageText.h"
#include "core/PathText.h"
#include "core/TextEncoding.h"
#include "core/LaunchPaths.h"

static const unsigned int JAPANESE = 932;

// For QCOMPARE, which shows a QByteArray's bytes when they differ
static QByteArray bytes(const std::string &text)
{
	return QByteArray(text.data(), (int)text.size());
}

class PathTextTests : public QObject
{
	Q_OBJECT

private slots:
	// --- The code pages known everywhere -------------------------------------

	void doubleByteCodePagesAreKnownOnEverySystem()
	{
		QVERIFY(isLeadByteIn(JAPANESE, '\x95'));
		QVERIFY(isLeadByteIn(JAPANESE, '\xE0'));
		QVERIFY(!isLeadByteIn(JAPANESE, '\x5C'));
		// Half-width katakana take one byte
		QVERIFY(!isLeadByteIn(JAPANESE, '\xB1'));
		QVERIFY(isLeadByteIn(936, '\x81'));  // Simplified Chinese
		QVERIFY(isLeadByteIn(949, '\xB0'));  // Korean
		QVERIFY(isLeadByteIn(950, '\xA4'));  // Traditional Chinese
		QVERIFY(!isLeadByteIn(1252, '\x95'));
		QVERIFY(!isLeadByteIn(CODE_PAGE_UTF8, '\x95'));
	}

	// --- File names --------------------------------------------------------

	void aFileNameIsAfterTheLastSeparator()
	{
		QCOMPARE(fileNameOf("C:\\Games\\SC\\StarCraft.exe", 0), std::string("StarCraft.exe"));
		QCOMPARE(fileNameOf("C:/Games/SC/StarCraft.exe", 0), std::string("StarCraft.exe"));
		QCOMPARE(fileNameOf("C:\\Games/SC\\StarCraft.exe", 0), std::string("StarCraft.exe"));
		QCOMPARE(fileNameOf("StarCraft.exe", 0), std::string("StarCraft.exe"));
		QCOMPARE(fileNameOf("C:\\Games\\", 0), std::string());
		QCOMPARE(fileNameOf("", 0), std::string());
	}

	void aFileNameEndingInALetterLikeABackslashIsKeptWhole()
	{
		QCOMPARE(bytes(fileNameOf("C:\\Games\\\x95\x5C.exe", JAPANESE)), bytes("\x95\x5C.exe"));
		QCOMPARE(bytes(fileNameOf("\x95\x5C\x95\x5C", JAPANESE)), bytes("\x95\x5C\x95\x5C"));
		// In UTF-8, that's no letter, and the byte is a backslash
		QCOMPARE(bytes(fileNameOf("C:\\Games\\\x95\x5C.exe", CODE_PAGE_UTF8)), bytes(".exe"));
	}

	void anotherFileNameKeepsTheFolder()
	{
		QCOMPARE(withFileName("C:\\Diablo II\\Diablo II.exe", "Game.exe", 0), std::string("C:\\Diablo II\\Game.exe"));
		QCOMPARE(withFileName("C:/Diablo II/Diablo II.exe", "Game.exe", 0), std::string("C:/Diablo II/Game.exe"));
		QCOMPARE(withFileName("Diablo II.exe", "Game.exe", 0), std::string("Game.exe"));
		QCOMPARE(withFileName("C:\\Diablo II\\", "Game.exe", 0), std::string("C:\\Diablo II\\Game.exe"));
	}

	void anotherFileNameReplacesALetterLikeABackslash()
	{
		QCOMPARE(bytes(withFileName("C:\\\x95\x5C\\Launcher.exe", "Game.exe", JAPANESE)), bytes("C:\\\x95\x5C\\Game.exe"));
		QCOMPARE(bytes(withFileName("C:\\\x95\x5CLauncher.exe", "Game.exe", JAPANESE)), bytes("C:\\Game.exe"));
	}

	// --- Joining -----------------------------------------------------------

	void joiningAddsOneBackslash()
	{
		QCOMPARE(joinPath("C:\\Games", "Game.exe", 0), std::string("C:\\Games\\Game.exe"));
		QCOMPARE(joinPath("C:\\Games\\", "Game.exe", 0), std::string("C:\\Games\\Game.exe"));
		QCOMPARE(joinPath("C:/Games/", "Game.exe", 0), std::string("C:/Games/Game.exe"));
		QCOMPARE(joinPath("C:\\", "Game.exe", 0), std::string("C:\\Game.exe"));
	}

	void joiningWithNothingGivesTheOther()
	{
		QCOMPARE(joinPath("", "Game.exe", 0), std::string("Game.exe"));
		QCOMPARE(joinPath("C:\\Games", "", 0), std::string("C:\\Games"));
		QCOMPARE(joinPath("", "", 0), std::string());
	}

	void joiningToAFolderEndingInALetterLikeABackslashAddsOne()
	{
		QCOMPARE(bytes(joinPath("C:\\\x95\x5C", "Game.exe", JAPANESE)), bytes("C:\\\x95\x5C\\Game.exe"));
		QCOMPARE(bytes(joinPath("C:\\\x95\x5C\\", "Game.exe", JAPANESE)), bytes("C:\\\x95\x5C\\Game.exe"));
	}

	// --- Separators at the end ---------------------------------------------

	void separatorsAtTheEndAreRemoved()
	{
		QCOMPARE(withoutTrailingSeparator("C:\\Games\\", 0), std::string("C:\\Games"));
		QCOMPARE(withoutTrailingSeparator("C:\\Games\\\\", 0), std::string("C:\\Games"));
		QCOMPARE(withoutTrailingSeparator("C:/Games/", 0), std::string("C:/Games"));
		QCOMPARE(withoutTrailingSeparator("C:\\Games", 0), std::string("C:\\Games"));
		QCOMPARE(withoutTrailingSeparator("", 0), std::string());
	}

	// Without its backslash, the root of a drive would be the current folder on that drive
	void aRootKeepsItsSeparator()
	{
		QCOMPARE(withoutTrailingSeparator("C:\\", 0), std::string("C:\\"));
		QCOMPARE(withoutTrailingSeparator("C:\\\\", 0), std::string("C:\\"));
		QCOMPARE(withoutTrailingSeparator("\\", 0), std::string("\\"));
	}

	void aLetterLikeABackslashIsNotRemoved()
	{
		QCOMPARE(bytes(withoutTrailingSeparator("C:\\\x95\x5C", JAPANESE)), bytes("C:\\\x95\x5C"));
		QCOMPARE(bytes(withoutTrailingSeparator("C:\\\x95\x5C\\", JAPANESE)), bytes("C:\\\x95\x5C"));
	}

	// --- Extensions --------------------------------------------------------

	void anExtensionIsAfterTheFileNamesLastDot()
	{
		QCOMPARE(extensionOf("C:\\Mods\\mod.MPQ", 0), std::string("MPQ"));
		QCOMPARE(extensionOf("C:\\Mods\\my.mod.v2.mpq", 0), std::string("mpq"));
		QCOMPARE(extensionOf("C:\\my.mods\\mod", 0), std::string());
		QCOMPARE(extensionOf("C:/my.mods/mod", 0), std::string());
		QCOMPARE(extensionOf("mod.", 0), std::string());
		QCOMPARE(extensionOf(".mpq", 0), std::string("mpq"));
		QCOMPARE(extensionOf("", 0), std::string());
	}

	void anExtensionAfterALetterLikeABackslashIsFound()
	{
		QCOMPARE(bytes(extensionOf("C:\\a.b\x95\x5Cmpq", JAPANESE)), bytes("b\x95\x5Cmpq"));
		QCOMPARE(bytes(extensionOf("C:\\\x95\x5C.txt", JAPANESE)), bytes("txt"));
	}

	void anExtensionIsMatchedInAnyCaseWithANameBeforeIt()
	{
		QVERIFY(hasExtension("C:\\Mods\\mod.MPQ", "mpq", 0));
		QVERIFY(hasExtension("mod.mpq", "MPQ", 0));
		QVERIFY(!hasExtension("mod.mpqx", "mpq", 0));
		QVERIFY(!hasExtension("mod.exe.bak", "exe", 0));
		QVERIFY(!hasExtension("C:\\my.exe\\mod", "exe", 0));
		QVERIFY(!hasExtension("C:\\Mods\\.exe", "exe", 0));
		QVERIFY(hasExtension("C:\\Mods\\\x90\xab\x94\x5c.exe", "exe", JAPANESE));
		QVERIFY(!hasExtension("C:\\\x90\xab\x94\x5c\\.exe", "exe", JAPANESE));
	}

	// --- Letter case -------------------------------------------------------

	void englishLettersAreMadeLowerCase()
	{
		QCOMPARE(toLowerAscii("C:\\GAMES\\StarCraft.EXE", 0), std::string("c:\\games\\starcraft.exe"));
		QCOMPARE(bytes(toLowerAscii("G\xc3\x85", CODE_PAGE_UTF8)), bytes("g\xc3\x85"));
	}

	// The second byte of ア is an 'A', and with an 'a' it would be another letter
	void theSecondByteOfALetterKeepsItsCase()
	{
		QCOMPARE(bytes(toLowerAscii("\x83\x41" "A", JAPANESE)), bytes("\x83\x41" "a"));
		QVERIFY(!equalsIgnoringCase("\x83\x41", "\x83\x61", JAPANESE));
		QVERIFY(equalsIgnoringCase("\x83\x41" "A.EXE", "\x83\x41" "a.exe", JAPANESE));
	}

	void caseIsIgnoredForEnglishLettersOnly()
	{
		QVERIFY(equalsIgnoringCase("GAME.exe", "game.EXE", 0));
		QVERIFY(!equalsIgnoringCase("Game.exe", "Game.ex", 0));
		QVERIFY(!equalsIgnoringCase("G\xc3\x85", "G\xc3\xa5", CODE_PAGE_UTF8));
	}

	// --- The folder a file is in -------------------------------------------

	void aFoldersParentIsFoundWithEitherSeparator()
	{
		QCOMPARE(parentDirectory("C:\\Games\\SC\\Game.exe"), std::string("C:\\Games\\SC"));
		QCOMPARE(parentDirectory("C:/Games/SC/Game.exe"), std::string("C:/Games/SC"));
		QCOMPARE(parentDirectory("C:/Game.exe"), std::string("C:/"));
	}

	void aParentEndingInALetterLikeABackslashIsKeptWhole()
	{
		QCOMPARE(bytes(parentDirectory("C:\\\x95\x5C\\Game.exe", JAPANESE)), bytes("C:\\\x95\x5C"));
		QCOMPARE(bytes(parentDirectory("C:\\\x95\x5C", JAPANESE)), bytes("C:\\"));
	}

	void joiningIntoABufferUnderstandsTheCodePage()
	{
		char out[64];
		QVERIFY(joinPath("C:\\\x95\x5C", "Game.exe", out, sizeof(out), JAPANESE));
		QCOMPARE(QByteArray(out), QByteArray("C:\\\x95\x5C\\Game.exe"));
		QVERIFY(joinPath("C:/Games/", "Game.exe", out, sizeof(out)));
		QCOMPARE(QByteArray(out), QByteArray("C:/Games/Game.exe"));
	}
};

QTEST_GUILESS_MAIN(PathTextTests)
#include "tst_pathtext.moc"
