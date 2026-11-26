/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

// tst_qdebug.cpp : Tests the debug log, which debug builds of the patcher
// write to the temporary folder. The functions behind the QDebug macros are
// built in release builds too, so they're called directly.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <QFile>
#include <cstdarg>
#include <string>
#include "common/QDebug.h"

namespace
{
	BOOL writeEntry(LPCSTR lpszFormat, ...)
	{
		va_list params;
		va_start(params, lpszFormat);
		BOOL bResult = QDebugWriteEntryFn(lpszFormat, params);
		va_end(params);
		return bResult;
	}

	// Whether another handle can be opened on the file, which the log's own
	// handle doesn't allow while it's open
	bool isOpen(const QString &path)
	{
		HANDLE hFile = CreateFileA(path.toLocal8Bit().constData(), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
		if (hFile == INVALID_HANDLE_VALUE)
			return GetLastError() == ERROR_SHARING_VIOLATION;
		CloseHandle(hFile);
		return false;
	}
}

class QDebugTests : public QObject
{
	Q_OBJECT

private:
	QString logFile;

	QString openLog()
	{
		char szFileName[MAX_PATH + 1] = "";
		if (!QDebugOpenLogFileFn("QDebugTests", szFileName, sizeof(szFileName)))
			return QString();
		logFile = QString::fromLocal8Bit(szFileName);
		return logFile;
	}

private slots:
	void cleanup()
	{
		QDebugCloseLogFileFn();
		if (!logFile.isEmpty())
			QFile::remove(logFile);
		logFile.clear();
	}

	void closingTheLogClosesTheFile()
	{
		const QString path = openLog();
		QVERIFY(!path.isEmpty());
		QVERIFY(isOpen(path));

		QVERIFY(QDebugCloseLogFileFn());
		QVERIFY(!isOpen(path));
		QVERIFY(QFile::exists(path));
	}

	void closingAndDeletingTheLogDeletesTheFile()
	{
		const QString path = openLog();
		QVERIFY(!path.isEmpty());

		QVERIFY(QDebugCloseDeleteLogFileFn());
		QVERIFY(!QFile::exists(path));
	}

	void closingWithoutALogFails()
	{
		QVERIFY(!QDebugCloseLogFileFn());
		QVERIFY(!QDebugCloseDeleteLogFileFn());
	}

	void writingWithoutALogFails()
	{
		QVERIFY(!writeEntry("Nothing to write to"));
	}

	void anEntryIsWrittenOnALineOfItsOwn()
	{
		const QString path = openLog();
		QVERIFY(writeEntry("Entry %d", 42));
		QVERIFY(QDebugCloseLogFileFn());

		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QByteArray contents = file.readAll();
		QVERIFY2(contents.endsWith(": Entry 42\r\n"), contents.constData());
	}

	// Paths in entries have no limit, and used to run past the end of the buffer
	void aLongEntryIsCutShort()
	{
		const QString path = openLog();
		const std::string longText(20000, 'x');
		writeEntry("Long: %s", longText.c_str());
		QVERIFY(writeEntry("After"));
		QVERIFY(QDebugCloseLogFileFn());

		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QList<QByteArray> lines = file.readAll().split('\n');
		QCOMPARE(lines.size(), 3);  // The last is empty
		QVERIFY(lines[0].contains("Long: xxx"));
		QVERIFY(lines[0].size() < 20000);
		QVERIFY(lines[0].endsWith('\r'));
		QVERIFY(lines[1].endsWith(": After\r"));
	}

	// The temporary folder's path already ends in a backslash
	void theLogIsInTheTemporaryFolder()
	{
		const QString path = openLog();
		QVERIFY(!path.isEmpty());

		char szTempPath[MAX_PATH + 1];
		QVERIFY(GetTempPathA(sizeof(szTempPath), szTempPath));
		QVERIFY2(path.startsWith(QString::fromLocal8Bit(szTempPath)), qPrintable(path));
		QVERIFY2(!path.contains("\\\\"), qPrintable(path));
		QVERIFY(QFileInfo(path).fileName().startsWith("QDebugTests log - "));
	}

	// The file name used to run past the end of its buffer
	void aNameTooLongForAPathFails()
	{
		const std::string longName(MAX_PATH, 'n');
		char szFileName[MAX_PATH + 1] = "";
		QVERIFY(!QDebugOpenLogFileFn(longName.c_str(), szFileName, sizeof(szFileName)));
		QVERIFY(!writeEntry("Nothing to write to"));
	}

	// The caller's buffer is always terminated
	void aShortBufferGetsTheStartOfTheName()
	{
		char szFileName[8];
		memset(szFileName, 'z', sizeof(szFileName));
		QVERIFY(QDebugOpenLogFileFn("QDebugTests", szFileName, sizeof(szFileName)));
		char szTempPath[MAX_PATH + 1];
		GetTempPathA(sizeof(szTempPath), szTempPath);
		QCOMPARE(QByteArray(szFileName), QByteArray(szTempPath, sizeof(szFileName) - 1));
		QVERIFY(QDebugCloseDeleteLogFileFn());
	}
};

QTEST_GUILESS_MAIN(QDebugTests)
#include "tst_qdebug.moc"
