/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_system.cpp : Tests what core asks of the system (core/System.h), text in
// the system code page (core/TextEncoding.h), and the path helpers built on
// them, on Windows and elsewhere alike. Each test holds on every system; where
// the answer is the system's own, such as which paths are full ones, it's
// asked of a path that's the same kind on every system.

#ifdef _WIN32
// Before Qt, whose qresource.h has the same include guard
#include "common/QResource.h"
#endif
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <string>
#include "core/System.h"
#include "core/TextEncoding.h"
#include "core/CodePageText.h"
#include "core/LaunchPaths.h"
#include "core/PluginDescription.h"
#include "testpe.h"

class SystemTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;

	// A path in the temporary folder, as the system writes it
	std::string pathTo(const QString &name) const
	{
		return QDir::toNativeSeparators(tempDir->path() + "/" + name).toStdString();
	}

	std::string createFile(const QString &name, const QByteArray &contents = "x") const
	{
		QFile file(tempDir->path() + "/" + name);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test file");
		file.write(contents);
		return pathTo(name);
	}

private slots:
#ifdef _WIN32
	// On Windows, temporary files are made in the run's folder, as MPQDraft makes them
	void initTestCase()
	{
		QResourceInitialize();
	}

	void cleanupTestCase()
	{
		DeleteTemporaryFiles();
		QResourceDestroy();
	}
#endif

	void init()
	{
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
	}

	// --- Files --------------------------------------------------------------

	void aFileExists()
	{
		const std::string path = createFile("file.txt");
		QVERIFY(fileExists(path));
		QVERIFY(fileExistsUtf8(path));
	}

	void aFolderIsNotAFile()
	{
		QVERIFY(QDir(tempDir->path()).mkdir("folder"));
		QVERIFY(!fileExists(pathTo("folder")));
		QVERIFY(!fileExistsUtf8(pathTo("folder")));
	}

	void aMissingFileDoesNotExist()
	{
		QVERIFY(!fileExists(pathTo("missing.txt")));
		QVERIFY(!fileExistsUtf8(pathTo("missing.txt")));
	}

	void aFileIsDeleted()
	{
		const std::string path = createFile("file.txt");
		QVERIFY(deleteFile(path));
		QVERIFY(!fileExists(path));
		QVERIFY(!deleteFile(path));
	}

	void aTemporaryFileIsNewAndNamedWithItsPrefix()
	{
		const std::string first = createTemporaryFile("mqt");
		const std::string second = createTemporaryFile("mqt");
		QVERIFY(!first.empty());
		QVERIFY(first != second);
		QVERIFY(fileExists(first));
		QCOMPARE(QFileInfo(QString::fromStdString(first)).size(), qint64(0));
		QVERIFY(QFileInfo(QString::fromStdString(first)).fileName().startsWith("mqt", Qt::CaseInsensitive));
		QVERIFY(deleteFile(first));
		QVERIFY(deleteFile(second));
	}

	void aFolderInTheTemporaryFolderIsAFullPath()
	{
		QVERIFY(!isRelativePath(pathTo("Game.exe")));
		QVERIFY(!isRelativePathUtf8(pathTo("Game.exe")));
		QVERIFY(isRelativePath("Game.exe"));
		QVERIFY(isRelativePathUtf8("Mods/Game.exe"));
	}

	void dotsAreResolved()
	{
		const QString separator = QDir::separator();
		const std::string path = pathTo("Mods" + separator + "." + separator + "Old" + separator + ".." + separator + "Game.exe");
		std::string canonical;
		QVERIFY(canonicalPath(path, canonical));
		QCOMPARE(canonical, pathTo("Mods" + separator + "Game.exe"));
	}

	void aRelativePathIsMadeFull()
	{
		const std::string full = fullPathUtf8("Game.exe");
		QVERIFY(!isRelativePathUtf8(full));
		QCOMPARE(QFileInfo(QString::fromStdString(full)).fileName(), QString("Game.exe"));
	}

	void aRelativeTargetIsTakenFromTheFolderItsGiven()
	{
		const std::string folder = pathTo("Games");
		const std::string separator = QString(QDir::separator()).toStdString();
		QCOMPARE(pathFromFolder(pathTo("Other.exe"), folder), pathTo("Other.exe"));
		QCOMPARE(pathFromFolder("", folder), folder);
	}

	// --- What only Windows has ----------------------------------------------

	void aKeyThatIsNotThereHasNoValues()
	{
		QVERIFY(registryStrings("Software\\MPQDraft tests\\No such key", "No such value").empty());
	}

	void aFileThatIsNotADllIsNotLoaded()
	{
		const std::string path = createFile("plugin.qdp", "not a DLL");
		unsigned long error = 0;
		QVERIFY(!loadLibrary(path, true, error));
		QVERIFY(error != 0);
	}

	void aFileThatIsNotADllHasNoResources()
	{
		bool found = true;
		std::string data = "left over";
		unsigned long error = 0;
		QVERIFY(!readLibraryResource(createFile("plugin.qdp", "not a DLL"), PLUGIN_DESCRIPTION_RESOURCE, 10, 1024, found, data, error));
		QVERIFY(!found);
		QVERIFY(data.empty());
		QVERIFY(error != 0);
	}

	// Windows' texts for some errors have a place for the file they're about
	void systemErrorTextsNameTheFile()
	{
#ifdef _WIN32
		const std::string text = systemErrorText(ERROR_BAD_EXE_FORMAT, "Broken.qdp");
		QVERIFY2(text.find("%1") == std::string::npos, text.c_str());
		QVERIFY2(text.find("Broken.qdp") != std::string::npos, text.c_str());
#else
		QSKIP("Only Windows has texts for its errors");
#endif
	}

	void aFileThatIsNotAProgramHasNoVersion()
	{
		QCOMPARE(getProgramVersion(createFile("Game.exe", "not a program")), std::string());
		QCOMPARE(getProgramVersion(""), std::string());
	}

	void aProgramHasAnIconIfItsResourcesHaveOne()
	{
		const unsigned int ICON = 3, GROUP_ICON = 14, RCDATA = 10;
		// One icon of 32 by 32 in 24 bits: its group, which names the icon with ID 1, and the icon
		const QByteArray group = QByteArray::fromHex("000001000100" "20200000" "0100" "1800" "a80c0000" "0100");
		QByteArray icon = QByteArray::fromHex("28000000" "20000000" "40000000" "0100" "1800");
		icon.append(QByteArray(0xca8 - icon.size(), '\0'));
		QVERIFY(programHasIconUtf8(createFile("Icon.exe", makeTestPE({{ICON, 1, icon}, {GROUP_ICON, 1, group}}))));
		QVERIFY(programHasIconUtf8(createFile("Named.exe", makeTestPE({{ICON, 1, icon}, {GROUP_ICON, "MAINICON", group}}))));
		QVERIFY(!programHasIconUtf8(createFile("Plain.exe", makeTestPE({{RCDATA, "TEXT", "text"}}))));
		QVERIFY(!programHasIconUtf8(createFile("Text.exe", "not a program")));
		QVERIFY(!programHasIconUtf8(pathTo("Missing.exe")));
		QVERIFY(!programHasIconUtf8(""));
	}

	void theSystemLanguageIsALanguageTag()
	{
		const std::string tag = systemLanguageTag();
		QVERIFY(!tag.empty());
		QVERIFY(tag[0] != '-');
		for (char c : tag)
			QVERIFY2((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-', tag.c_str());
	}

	// --- Text in the system code page ---------------------------------------

	// English letters are the same in every code page
	void englishTextIsTheSameInTheSystemCodePage()
	{
		std::string ansi;
		QVERIFY(utf8ToAnsi("Game 1.exe", ansi));
		QCOMPARE(ansi, std::string("Game 1.exe"));
		QCOMPARE(ansiToUtf8("Game 1.exe"), std::string("Game 1.exe"));
		QCOMPARE(utf8ToAnsiLossy("Game 1.exe"), std::string("Game 1.exe"));
		QCOMPARE(lengthInCodePage("Game", 0), size_t(4));
	}

	void invalidUtf8IsRefused()
	{
		std::string ansi = "left over";
		QVERIFY(!utf8ToAnsi("Game\xff.exe", ansi));
		QVERIFY(ansi.empty());
		QVERIFY(!utf8ToAnsi("\xc0\xaf", ansi));  // An overlong '/'
	}

	void utf8BecomesWide()
	{
		QCOMPARE(utf8ToWide("G\xc3\xa5"), std::wstring(L"Gå"));
		QCOMPARE(utf8ToWide("\xff"), std::wstring(L"�"));
		std::string text;
		QVERIFY(wideToAnsi(L"Game", text));
		QCOMPARE(text, std::string("Game"));
	}

	void englishLettersAreNeverLeadBytes()
	{
		QVERIFY(!isLeadByteIn(0, 'a'));
		QVERIFY(!isLeadByteIn(0, '\\'));
		QVERIFY(!isLeadByteIn(CODE_PAGE_UTF8, (char)0xC3));
		QVERIFY(systemCodePage() != 0);
	}

	void caseIsIgnoredForEnglishLettersOnly()
	{
		QVERIFY(equalsIgnoringCase("GAME.exe", "game.EXE", 0));
		QVERIFY(!equalsIgnoringCase("Game.exe", "Game.ex", 0));
		QVERIFY(!equalsIgnoringCase("G\xc3\x85", "G\xc3\xa5", CODE_PAGE_UTF8));
	}
};

QTEST_GUILESS_MAIN(SystemTests)
#include "tst_system.moc"
