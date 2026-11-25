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

private slots:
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
