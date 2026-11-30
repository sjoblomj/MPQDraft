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
#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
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

	// It's wanted most while the game runs or hangs
	void theLogCanBeReadWhileItsOpen()
	{
		const QString path = openLog();
		QVERIFY(writeEntry("Readable"));
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		QVERIFY(file.readAll().contains("Readable"));
	}

	// Two processes started together, as a launcher and its game, get logs of their own
	void theLogIsNamedForItsProcess()
	{
		const QString path = openLog();
		QVERIFY2(QFileInfo(path).fileName().contains(QString::number(GetCurrentProcessId())), qPrintable(path));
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

	// --- Turned on as the program runs ----------------------------------------

	// A release build writes the log too, when one is open, so a user can send it
	void entriesAreWrittenInEveryBuild()
	{
		const QString path = openLog();
		QVERIFY(!path.isEmpty());
		QVERIFY(QDebugIsLogging());
		QDebugWriteEntry("The value is %d", 42);
		QVERIFY(QDebugCloseLogFileFn());
		QVERIFY(!QDebugIsLogging());

		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		QVERIFY(file.readAll().contains("The value is 42"));
	}

	// MPQDRAFT_DEBUG_LOG names the folder, or anything else for the temporary folder
	void theFolderComesFromTheEnvironment()
	{
		qunsetenv("MPQDRAFT_DEBUG_LOG");
		QCOMPARE(QDebugLogFolder(), std::string());

		QTemporaryDir folder;
		const std::string path = QDir::toNativeSeparators(folder.path()).toLocal8Bit().toStdString();
		qputenv("MPQDRAFT_DEBUG_LOG", path.c_str());
		QCOMPARE(QDebugLogFolder(), path);

		qputenv("MPQDRAFT_DEBUG_LOG", "1");
		char szTempPath[MAX_PATH + 1];
		GetTempPathA(sizeof(szTempPath), szTempPath);
		std::string temp = szTempPath;
		if (!temp.empty() && temp.back() == '\\')
			temp.pop_back();
		QCOMPARE(QDebugLogFolder(), temp);
		qunsetenv("MPQDRAFT_DEBUG_LOG");
	}

	// Without the folder there's no log, and nothing is written
	void theLogIsOnlyOpenedWhenTurnedOn()
	{
		qunsetenv("MPQDRAFT_DEBUG_LOG");
		QVERIFY(!QDebugOpenLogFile("QDebugTests", NULL, 0));
		QVERIFY(!QDebugIsLogging());

		QTemporaryDir folder;
		qputenv("MPQDRAFT_DEBUG_LOG", QDir::toNativeSeparators(folder.path()).toLocal8Bit());
		char szFileName[MAX_PATH + 1] = "";
		QVERIFY(QDebugOpenLogFile("QDebugTests", szFileName, sizeof(szFileName)));
		logFile = QString::fromLocal8Bit(szFileName);
		QCOMPARE(QFileInfo(logFile).absolutePath(), QFileInfo(folder.path()).absoluteFilePath());
		QVERIFY(QFileInfo(logFile).fileName().startsWith("QDebugTests log - "));
		qunsetenv("MPQDRAFT_DEBUG_LOG");
	}

	void aLogCanBeOpenedInAFolderGiven()
	{
		QTemporaryDir folder;
		char szFileName[MAX_PATH + 1] = "";
		QVERIFY(!QDebugOpenLogFileIn("", "QDebugTests", szFileName, sizeof(szFileName)));
		QVERIFY(QDebugOpenLogFileIn(QDir::toNativeSeparators(folder.path()).toLocal8Bit().constData(), "QDebugTests", szFileName, sizeof(szFileName)));
		logFile = QString::fromLocal8Bit(szFileName);
		QVERIFY(QFile::exists(logFile));
		QCOMPARE(QFileInfo(logFile).absolutePath(), QFileInfo(folder.path()).absoluteFilePath());
	}
};

QTEST_GUILESS_MAIN(QDebugTests)
#include "tst_qdebug.moc"
