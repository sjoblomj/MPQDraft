/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_efs.cpp : Tests the Embedded File System, which holds plugins and their
// files in SEMPQs.

#define NOMINMAX
#include <windows.h>
// Before Qt's headers, as Qt's qresource.h uses the same include guard
#include "common/QResource.h"
#include "core/ModuleNames.h"
#include <QtTest>
#include <QFile>
#include <QTemporaryDir>

class EFSTests : public QObject
{
	Q_OBJECT

private:
	// Leaves that byte in the part of the stack that the next calls will use
	Q_NEVER_INLINE static void useTheStack(BYTE byFill)
	{
		volatile BYTE buffer[4096];
		for (size_t i = 0; i < sizeof(buffer); i++)
			buffer[i] = byFill;
	}

	// A file as a SEMPQ is: something else first, as the stub is, and then two
	// embedded files, "first" and "second". Where the embedded files' header
	// starts is returned in headerOffset.
	static QByteArray fileWithEmbeddedFiles(int& headerOffset)
	{
		QTemporaryDir dir;
		const QByteArray efsPath = QDir::toNativeSeparators(dir.filePath("sempq.bin")).toLocal8Bit();
		QFile stub(efsPath);
		if (!stub.open(QIODevice::WriteOnly) || stub.write(QByteArray(1000, '\0')) != 1000)
			qFatal("Could not create a test file");
		stub.close();

		EFSHANDLEFORWRITE hEFS = OpenEFSFileForWrite(efsPath.constData(), 0);
		if (!hEFS)
			qFatal("Could not add embedded files to a test file");
		int nFileID = 1;
		for (const char* lpszContents : {"first", "second"})
		{
			const QString filePath = dir.filePath(QString("file%1.txt").arg(nFileID));
			QFile file(filePath);
			if (!file.open(QIODevice::WriteOnly) || file.write(lpszContents) < 0)
				qFatal("Could not create a test file");
			file.close();
			if (!AddToEFSFile(hEFS, QDir::toNativeSeparators(filePath).toLocal8Bit().constData(), 1, nFileID++, 0, 0))
				qFatal("Could not embed a test file");
		}
		if (!CloseEFSFileForWrite(hEFS))
			qFatal("Could not finish a test file");

		QFile efsFile(efsPath);
		if (!efsFile.open(QIODevice::ReadOnly))
			qFatal("Could not read a test file");
		headerOffset = 1024;	// The next multiple of 512 after the stub
		return efsFile.readAll();
	}

	// The 32-bit numbers of the header, and of the directory's entries, which are six numbers each
	static quint32* headerOf(QByteArray& data, int headerOffset)
	{
		return (quint32*)(data.data() + headerOffset);
	}
	static quint32* directoryOf(QByteArray& data, int headerOffset)
	{
		return (quint32*)(data.data() + headerOffset + headerOf(data, headerOffset)[3]);
	}
	enum { HEADER_FILE_SIZE = 2, HEADER_DIRECTORY_OFFSET = 3, HEADER_ENTRIES = 4, ENTRY_OFFSET = 3, ENTRY_SIZE = 4 };

	static bool isAccepted(const QByteArray& data)
	{
		return GetEFSHandleFromMappedFile((const BYTE*)data.constData(), (DWORD)data.size()) != NULL;
	}

private slots:
	// --- Embedded files that are damaged -------------------------------------
	// A SEMPQ may be cut short or damaged on its way to the player. Its stub then
	// has to notice, rather than read outside the file. The numbers are the
	// file's own, so sums of them may be too large for 32 bits.

	void embeddedFilesAreFoundAfterTheStub()
	{
		int headerOffset = 0;
		QByteArray data = fileWithEmbeddedFiles(headerOffset);
		QCOMPARE(QByteArray(data.constData() + headerOffset, 4), QByteArray("EFS "));
		QCOMPARE((int)headerOf(data, headerOffset)[HEADER_ENTRIES], 2);

		EFSHANDLEFORREAD hRead = GetEFSHandleFromMappedFile((const BYTE*)data.constData(), (DWORD)data.size());
		QVERIFY(hRead);
		LPCVOID lpData = NULL;
		DWORD nSize = 0;
		QVERIFY(LookupEFSFile(hRead, 1, 2, &lpData, &nSize, NULL));
		QCOMPARE(QByteArray((const char*)lpData, (int)nSize), QByteArray("second"));
	}

	// One byte past the end, which is still less than the size of the whole file, stub included
	void aFileReachingPastTheEndIsRefused()
	{
		int headerOffset = 0;
		QByteArray data = fileWithEmbeddedFiles(headerOffset);
		quint32* entry = directoryOf(data, headerOffset);
		entry[ENTRY_SIZE] = (quint32)(data.size() - headerOffset) - entry[ENTRY_OFFSET] + 1;
		QVERIFY(!isAccepted(data));
	}

	void aFileWhoseEndIsTooLargeANumberIsRefused()
	{
		int headerOffset = 0;
		QByteArray data = fileWithEmbeddedFiles(headerOffset);
		quint32* entry = directoryOf(data, headerOffset) + 6;	// The second file
		entry[ENTRY_OFFSET] = 0xFFFFFFF0;
		entry[ENTRY_SIZE] = 0x20;
		QVERIFY(!isAccepted(data));
	}

	// 24 bytes an entry, which for this many is 8 bytes more than 32 bits hold
	void aDirectoryWhoseSizeIsTooLargeANumberIsRefused()
	{
		int headerOffset = 0;
		QByteArray data = fileWithEmbeddedFiles(headerOffset);
		headerOf(data, headerOffset)[HEADER_ENTRIES] = 0x0AAAAAAB;
		QVERIFY(!isAccepted(data));
	}

	void aDirectoryPastTheEndIsRefused()
	{
		int headerOffset = 0;
		QByteArray data = fileWithEmbeddedFiles(headerOffset);
		// With the 1024 bytes before the header, one more than 32 bits hold, which would make the start of the stub the directory
		headerOf(data, headerOffset)[HEADER_DIRECTORY_OFFSET] = 0xFFFFFC00;
		headerOf(data, headerOffset)[HEADER_ENTRIES] = 1;
		QVERIFY(!isAccepted(data));
	}

	void aTotalSizePastTheEndIsRefused()
	{
		int headerOffset = 0;
		QByteArray data = fileWithEmbeddedFiles(headerOffset);
		headerOf(data, headerOffset)[HEADER_FILE_SIZE] = 0xFFFFFC40;	// With the 1024 bytes before the header, 64 past what 32 bits hold
		QVERIFY(!isAccepted(data));
	}

	// A SEMPQ is always made from the stub alone
	void filesCannotBeAddedToAFileThatHasSomeAlready()
	{
		QTemporaryDir dir;
		int headerOffset = 0;
		const QByteArray data = fileWithEmbeddedFiles(headerOffset);
		const QByteArray efsPath = QDir::toNativeSeparators(dir.filePath("sempq.bin")).toLocal8Bit();
		QFile file(efsPath);
		QVERIFY(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
		file.close();

		QVERIFY(!OpenEFSFileForWrite(efsPath.constData(), 0));
		QFile again(efsPath);
		QVERIFY(again.open(QIODevice::ReadOnly));
		QCOMPARE(again.readAll(), data);
	}

	// Storm looks for an MPQ at every 512 bytes of a SEMPQ, from its start, so
	// a file that's an MPQ itself, such as a plugin's file setting, mustn't
	// start at one, or Storm may take it for the SEMPQ's own MPQ
	void noFileStartsWhereStormLooksForAnMPQ()
	{
		QTemporaryDir dir;
		const QByteArray efsPath = QDir::toNativeSeparators(dir.filePath("sempq.bin")).toLocal8Bit();
		QFile empty(efsPath);
		QVERIFY(empty.open(QIODevice::WriteOnly));
		empty.close();

		// Files of several sizes, so that they start at every offset there is
		EFSHANDLEFORWRITE hEFS = OpenEFSFileForWrite(efsPath.constData(), 0);
		QVERIFY(hEFS);
		const int nFiles = 600;
		for (int i = 0; i < nFiles; i++)
		{
			const QString filePath = dir.filePath(QString("file%1.mpq").arg(i));
			QFile file(filePath);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write("MPQ\x1A");
			file.write(QByteArray(i % 7, char('a' + i % 26)));
			file.close();
			QVERIFY(AddToEFSFile(hEFS, QDir::toNativeSeparators(filePath).toLocal8Bit().constData(), 1, i + 1, 0, 0));
		}
		QVERIFY(CloseEFSFileForWrite(hEFS));

		QFile efsFile(efsPath);
		QVERIFY(efsFile.open(QIODevice::ReadOnly));
		const QByteArray data = efsFile.readAll();
		for (int offset = 0; offset + 4 <= data.size(); offset += 512)
			QVERIFY2(data.mid(offset, 4) != QByteArray("MPQ\x1A"), qPrintable(QString("An MPQ header at %1").arg(offset)));

		// The files are still all there, as they were
		EFSHANDLEFORREAD hRead = GetEFSHandleFromMappedFile((const BYTE*)data.constData(), (DWORD)data.size());
		QVERIFY(hRead);
		QCOMPARE((int)GetNumEFSFiles(hRead), nFiles);
		for (int i = 0; i < nFiles; i++)
		{
			LPCVOID lpData = NULL;
			DWORD nSize = 0;
			QVERIFY(LookupEFSFile(hRead, 1, i + 1, &lpData, &nSize, NULL));
			QCOMPARE((int)nSize, 4 + i % 7);
			QCOMPARE(QByteArray((const char*)lpData, 4), QByteArray("MPQ\x1A"));
		}
	}

	// The header ends with 12 bytes that aren't used, which must be empty rather
	// than whatever was in MPQDraft's memory
	void theHeadersUnusedPartIsEmpty()
	{
		QTemporaryDir dir;
		const QByteArray efsPath = QDir::toNativeSeparators(dir.filePath("sempq.bin")).toLocal8Bit();
		QFile empty(efsPath);
		QVERIFY(empty.open(QIODevice::WriteOnly));
		empty.close();

		const QString filePath = dir.filePath("file.txt");
		QFile file(filePath);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("contents");
		file.close();

		EFSHANDLEFORWRITE hEFS = OpenEFSFileForWrite(efsPath.constData(), 0);
		QVERIFY(hEFS);
		QVERIFY(AddToEFSFile(hEFS, QDir::toNativeSeparators(filePath).toLocal8Bit().constData(), 1, 1, 0, 0));
		useTheStack(0xCD);
		QVERIFY(CloseEFSFileForWrite(hEFS));

		QFile efsFile(efsPath);
		QVERIFY(efsFile.open(QIODevice::ReadOnly));
		const QByteArray header = efsFile.read(32);
		QCOMPARE(header.left(4), QByteArray("EFS "));
		QCOMPARE(header.mid(20).toHex(), QByteArray(12, '\0').toHex());
	}

	// The stub maps only this much of a SEMPQ, rather than the MPQ after it too, which
	// needs a free block of address space as large as the whole SEMPQ
	void theEndOfTheEmbeddedFilesIsFoundBeforeWhatFollowsThem()
	{
		int headerOffset = 0;
		QByteArray data = fileWithEmbeddedFiles(headerOffset);
		const int efsEnd = headerOffset + (int)headerOf(data, headerOffset)[HEADER_FILE_SIZE];
		QVERIFY(efsEnd <= data.size());
		data += QByteArray(100000, 'M');  // The MPQ

		QTemporaryDir dir;
		const QByteArray path = QDir::toNativeSeparators(dir.filePath("sempq.exe")).toLocal8Bit();
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(data);
		file.close();

		HANDLE hFile = CreateFileA(path.constData(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
		QVERIFY(hFile != INVALID_HANDLE_VALUE);
		DWORD dwEnd = 0;
		const BOOL bFound = FindEFSArchiveEnd(hFile, &dwEnd);
		CloseHandle(hFile);
		QVERIFY(bFound);
		QCOMPARE((int)dwEnd, efsEnd);

		// And they can be read from that much alone
		EFSHANDLEFORREAD hEFS = GetEFSHandleFromMappedFile((const BYTE*)data.constData(), dwEnd);
		QVERIFY(hEFS);
		LPCVOID lpData = NULL;
		DWORD dwSize = 0;
		QVERIFY(LookupEFSFile(hEFS, 1, 2, &lpData, &dwSize, NULL));
		QCOMPARE(QByteArray((const char*)lpData, (int)dwSize), QByteArray("second"));
	}

	// --- Module names --------------------------------------------------------

	void moduleNamesAreKeptWithoutTheirFolders()
	{
		const std::string text = FormatModuleNames({{{0x51440001, 0}, "C:\\Plugins\\Graft.dll"}, {{0x51440001, 2}, "C:\\Plugins\\data\\Units.dat"}});
		const std::map<ModuleKey, std::string> names = ParseModuleNames(text);
		QCOMPARE((int)names.size(), 2);
		QCOMPARE(QString::fromStdString(names.at(ModuleKey(0x51440001, 0))), QString("Graft.dll"));
		QCOMPARE(QString::fromStdString(names.at(ModuleKey(0x51440001, 2))), QString("Units.dat"));
	}

	void namesWithSpacesAreKept()
	{
		const std::map<ModuleKey, std::string> names = ParseModuleNames(FormatModuleNames({{{1, 0xFFFF0000}, "C:\\My Mods\\My Mod.mpq"}}));
		QCOMPARE(QString::fromStdString(names.at(ModuleKey(1, 0xFFFF0000))), QString("My Mod.mpq"));
	}

	// A SEMPQ comes from someone else
	void namesThatCouldLeadOutOfTheFolderAreRefused_data()
	{
		QTest::addColumn<QString>("name");
		QTest::newRow("parent") << "..";
		QTest::newRow("this") << ".";
		QTest::newRow("backslash") << "..\\..\\Windows\\evil.dll";
		QTest::newRow("slash") << "../evil.dll";
		QTest::newRow("drive") << "C:evil.dll";
		QTest::newRow("stream") << "file.txt:stream";
		QTest::newRow("empty") << "";
		QTest::newRow("trailing dot") << "evil.";
		QTest::newRow("trailing space") << "evil ";
		QTest::newRow("wildcard") << "*.dll";
		QTest::newRow("control") << "a\tb";
		QTest::newRow("too long") << QString(256, 'a');
	}

	void namesThatCouldLeadOutOfTheFolderAreRefused()
	{
		QFETCH(QString, name);
		QVERIFY(!IsSafeModuleName(name.toStdString()));
		QVERIFY(ParseModuleNames("1 2 " + name.toStdString() + "\n").empty());
	}

	void ordinaryNamesAreSafe()
	{
		QVERIFY(IsSafeModuleName("Graft.dll"));
		QVERIFY(IsSafeModuleName("My Mod (v2).mpq"));
		QVERIFY(IsSafeModuleName("..hidden"));
	}

	// On code page 932, the second byte of a letter such as 能 (0x94 0x5C) is a backslash
	void doubleByteNamesAreKeptWhole()
	{
		const std::string name = "\x8B\x40\x94\x5C.dll";  // 機能.dll
		QVERIFY(IsSafeModuleName(name, 932));
		QVERIFY(!IsSafeModuleName("\x94\x5C\\..\\evil.dll", 932));
		const std::map<ModuleKey, std::string> names = ParseModuleNames(FormatModuleNames({{{1, 2}, "C:\\Plugins\\" + name}}, 932), 932);
		QCOMPARE((int)names.size(), 1);
		QCOMPARE(QByteArray(names.at(ModuleKey(1, 2)).c_str()), QByteArray(name.c_str()));
	}

	void invalidLinesAreSkipped()
	{
		const std::map<ModuleKey, std::string> names = ParseModuleNames("nonsense\n1 2\nzz 2 a.dll\n1 2 good.dll\n");
		QCOMPARE((int)names.size(), 1);
		QCOMPARE(QString::fromStdString(names.at(ModuleKey(1, 2))), QString("good.dll"));
	}

	void eachPluginGetsAFolderOfItsOwn()
	{
		std::set<std::string> used;
		QCOMPARE(QString::fromStdString(ModuleUnpackPath("C:\\Temp\\MQD1", ModuleKey(0x51440001, 0), "Graft.dll", used)),
			QString("C:\\Temp\\MQD1\\51440001\\Graft.dll"));
		QCOMPARE(QString::fromStdString(ModuleUnpackPath("C:\\Temp\\MQD1", ModuleKey(0x51440002, 0), "Graft.dll", used)),
			QString("C:\\Temp\\MQD1\\51440002\\Graft.dll"));
	}

	// Two files of a plugin may have the same name, from different folders
	void aNameUsedAlreadyGoesInAFolderOfItsOwn()
	{
		std::set<std::string> used;
		ModuleUnpackPath("C:\\T", ModuleKey(1, 1), "data.bin", used);
		QCOMPARE(QString::fromStdString(ModuleUnpackPath("C:\\T", ModuleKey(1, 2), "DATA.BIN", used)),
			QString("C:\\T\\00000001\\00000002\\DATA.BIN"));
	}
};

QTEST_GUILESS_MAIN(EFSTests)
#include "tst_efs.moc"
