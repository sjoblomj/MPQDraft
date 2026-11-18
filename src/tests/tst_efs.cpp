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
#include <QtTest>
#include <QFile>
#include <QTemporaryDir>

class EFSTests : public QObject
{
	Q_OBJECT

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
};

QTEST_GUILESS_MAIN(EFSTests)
#include "tst_efs.moc"
