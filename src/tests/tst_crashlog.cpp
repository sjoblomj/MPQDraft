/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_crashlog.cpp : Tests of the crash log written when the game crashes.
// The log is written while the process is in a bad state, so most of these
// give it memory that can't be read, or registers that point nowhere, and check
// that it says so rather than crashing itself.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <cstring>
#include "dll/CrashLog.h"

namespace
{
	const DWORD PAGE = 0x1000;

	// A readable page followed by one that can't be read
	class TwoPages
	{
	public:
		TwoPages()
		{
			base = (BYTE*)VirtualAlloc(NULL, 2 * PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
			DWORD dwOld;
			VirtualProtect(base + PAGE, PAGE, PAGE_NOACCESS, &dwOld);
		}
		~TwoPages() { VirtualFree(base, 0, MEM_RELEASE); }

		BYTE* readable() const { return base; }
		BYTE* unreadable() const { return base + PAGE; }

	private:
		BYTE* base;
	};

	// Somewhere in this program's code
	void __attribute__((noinline)) somewhereInTheProgram() {}

	CONTEXT contextAt(DWORD eip, DWORD esp, DWORD ebp)
	{
		CONTEXT context;
		memset(&context, 0, sizeof(context));
		context.Eip = eip;
		context.Esp = esp;
		context.Ebp = ebp;
		context.Eax = 0x11111111;
		return context;
	}

	EXCEPTION_RECORD recordAt(DWORD dwCode, void* lpAddress)
	{
		EXCEPTION_RECORD record;
		memset(&record, 0, sizeof(record));
		record.ExceptionCode = dwCode;
		record.ExceptionAddress = lpAddress;
		return record;
	}

	QString programName()
	{
		char szPath[MAX_PATH] = "";
		GetModuleFileNameA(NULL, szPath, sizeof(szPath));
		return QFileInfo(QString::fromLocal8Bit(szPath)).fileName();
	}
}

class CrashLogTests : public QObject
{
	Q_OBJECT

private slots:
	// --- What can be read ------------------------------------------------------

	void memoryThatCanBeReadIsReadable()
	{
		TwoPages pages;
		int local = 0;
		QVERIFY(crashIsReadable(&local, sizeof(local)));
		QVERIFY(crashIsReadable(pages.readable(), PAGE));
	}

	void memoryThatCantBeReadIsNot()
	{
		TwoPages pages;
		QVERIFY(!crashIsReadable(pages.unreadable(), 1));
		QVERIFY(!crashIsReadable(NULL, 4));
		// Free memory too
		void* lpFreed = VirtualAlloc(NULL, PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
		VirtualFree(lpFreed, 0, MEM_RELEASE);
		QVERIFY(!crashIsReadable(lpFreed, 4));
	}

	// Each page it runs across is checked, not only the first
	void memoryThatRunsIntoAnUnreadablePageIsNotReadable()
	{
		TwoPages pages;
		QVERIFY(!crashIsReadable(pages.unreadable() - 4, 8));
	}

	void memoryThatWrapsAroundIsNotReadable()
	{
		QVERIFY(!crashIsReadable((void*)0xFFFFFFF0, 0x20));
	}

	// --- Where an address is ---------------------------------------------------

	void anAddressInAModuleIsGivenAsAPlaceInItsFile()
	{
		const QString where = QString::fromStdString(crashDescribeAddress((void*)&somewhereInTheProgram));
		QVERIFY2(QRegularExpression("^" + QRegularExpression::escape(programName()) + "\\+0x[0-9A-F]+$").match(where).hasMatch(), qPrintable(where));
	}

	void anAddressInNoModuleIsGivenAsItIs()
	{
		TwoPages pages;
		QCOMPARE(QString::fromStdString(crashDescribeAddress(pages.unreadable())),
			QString("0x%1").arg((quintptr)pages.unreadable(), 8, 16, QChar('0')).toUpper().replace("0X", "0x"));
		QCOMPARE(QString::fromStdString(crashDescribeAddress(NULL)), QString("0x00000000"));
	}

	// --- Dumps of memory -------------------------------------------------------

	void bytesAreDumpedInHexWithTheirText()
	{
		TwoPages pages;
		memcpy(pages.readable(), "ABCDEFGHIJKLMNOP\x01\x02", 18);
		const QStringList lines = QString::fromStdString(crashHexDump(pages.readable(), 18)).split("\r\n", Qt::SkipEmptyParts);
		QCOMPARE(lines.size(), 2);
		const QString address = QString("%1").arg((quintptr)pages.readable(), 8, 16, QChar('0')).toUpper();
		QCOMPARE(lines[0], address + ": 41 42 43 44 45 46 47 48 49 4A 4B 4C 4D 4E 4F 50  ABCDEFGHIJKLMNOP");
		QVERIFY2(lines[1].endsWith(": 01 02" + QString(14 * 3, ' ') + "  .."), qPrintable(lines[1]));
	}

	// The old log printed only the addresses
	void aDumpStopsWhereTheMemoryCantBeRead()
	{
		TwoPages pages;
		memset(pages.readable(), 0xAB, PAGE);
		const QString dump = QString::fromStdString(crashHexDump(pages.unreadable() - 32, 64));
		const QStringList lines = dump.split("\r\n", Qt::SkipEmptyParts);
		QCOMPARE(lines.size(), 3);
		QVERIFY(lines[0].contains("AB AB AB"));
		QVERIFY(lines[1].contains("AB AB AB"));
		QVERIFY2(lines[2].contains("can't be read"), qPrintable(dump));
	}

	void aDumpOfMemoryThatCantBeReadSaysSo()
	{
		TwoPages pages;
		QVERIFY(QString::fromStdString(crashHexDump(pages.unreadable(), 64)).contains("can't be read"));
		QVERIFY(QString::fromStdString(crashHexDump(NULL, 64)).contains("can't be read"));
	}

	// --- The whole log ---------------------------------------------------------

	void theLogSaysWhatHappenedAndWhere()
	{
		const EXCEPTION_RECORD record = recordAt(EXCEPTION_ACCESS_VIOLATION, (void*)&somewhereInTheProgram);
		const CONTEXT context = contextAt((DWORD)(UINT_PTR)&somewhereInTheProgram, 0, 0);
		const QString log = QString::fromStdString(crashFormatLog(record, context, "The game crashed"));
		QVERIFY2(log.contains("The game crashed"), qPrintable(log));
		QVERIFY(log.contains("C0000005"));
		QVERIFY(log.contains("EXCEPTION_ACCESS_VIOLATION"));
		QVERIFY(log.contains(programName() + "+0x"));
		QVERIFY(log.contains("EAX=11111111"));
	}

	// Each module loaded is listed with its whole path, which the W version of
	// the module list, built with UNICODE, cut to its first letter
	void theLogListsTheModulesByTheirPaths()
	{
		const EXCEPTION_RECORD record = recordAt(EXCEPTION_ACCESS_VIOLATION, NULL);
		const CONTEXT context = contextAt(0, 0, 0);
		const QString log = QString::fromStdString(crashFormatLog(record, context, "The game crashed"));

		const int nModules = log.indexOf("Modules:");
		QVERIFY2(nModules >= 0, qPrintable(log));
		const QString modules = log.mid(nModules);
		for (HMODULE hModule : {GetModuleHandleA(NULL), GetModuleHandleA("kernel32.dll")})
		{
			char szPath[MAX_PATH] = "";
			GetModuleFileNameA(hModule, szPath, sizeof(szPath));
			QVERIFY2(modules.contains(QString::fromLocal8Bit(szPath), Qt::CaseInsensitive), qPrintable(modules));
		}
	}

	// An unknown code is given as a number only
	void anUnknownExceptionIsGivenByItsCode()
	{
		const EXCEPTION_RECORD record = recordAt(0xE0001234, NULL);
		const CONTEXT context = contextAt(0, 0, 0);
		const QString log = QString::fromStdString(crashFormatLog(record, context, "The game crashed"));
		QVERIFY2(log.contains("E0001234"), qPrintable(log));
	}

	// The old handler read through EBP before checking it, and printed
	// whatever was left in its buffers when an address was in no module
	void registersThatPointNowhereDontCrashTheLog()
	{
		TwoPages pages;
		const DWORD dwNowhere = (DWORD)(UINT_PTR)pages.unreadable();
		const EXCEPTION_RECORD record = recordAt(EXCEPTION_ACCESS_VIOLATION, pages.unreadable());
		for (DWORD ebp : {dwNowhere, (DWORD)0, (DWORD)0x12345677, (DWORD)0xFFFFFFFC})
		{
			const CONTEXT context = contextAt(dwNowhere, dwNowhere, ebp);
			const QString log = QString::fromStdString(crashFormatLog(record, context, "The game crashed"));
			QVERIFY2(log.contains("can't be read"), qPrintable(log));
		}
	}

	// Frames are followed by EBP, as long as they're on this thread's stack
	// and go up it
	void theCallStackIsFollowedThroughItsFrames()
	{
		DWORD frames[3][2];
		frames[0][0] = (DWORD)(UINT_PTR)frames[1];
		frames[0][1] = 0xAAAA0001;
		frames[1][0] = (DWORD)(UINT_PTR)frames[2];
		frames[1][1] = 0xAAAA0002;
		frames[2][0] = 0;
		frames[2][1] = 0xAAAA0003;

		const EXCEPTION_RECORD record = recordAt(EXCEPTION_ACCESS_VIOLATION, NULL);
		const CONTEXT context = contextAt(0xAAAA0000, (DWORD)(UINT_PTR)frames, (DWORD)(UINT_PTR)frames[0]);
		const QString log = QString::fromStdString(crashFormatLog(record, context, "The game crashed"));
		for (const char* lpszAddress : {"0xAAAA0000", "0xAAAA0001", "0xAAAA0002", "0xAAAA0003"})
			QVERIFY2(log.contains(lpszAddress), qPrintable(log));
	}

	// Code built without frame pointers leaves anything in EBP
	void aFrameThatPointsBackStopsTheWalk()
	{
		DWORD frames[2][2];
		frames[0][0] = (DWORD)(UINT_PTR)frames[1];
		frames[0][1] = 0xAAAA0001;
		frames[1][0] = (DWORD)(UINT_PTR)frames[0];
		frames[1][1] = 0xAAAA0002;

		const EXCEPTION_RECORD record = recordAt(EXCEPTION_ACCESS_VIOLATION, NULL);
		const CONTEXT context = contextAt(0xAAAA0000, (DWORD)(UINT_PTR)frames, (DWORD)(UINT_PTR)frames[0]);
		const QString log = QString::fromStdString(crashFormatLog(record, context, "The game crashed"));
		QCOMPARE(log.count("0xAAAA0002"), 1);
	}

	// A frame off the stack isn't followed, even if it can be read
	void aFrameOffTheStackIsNotFollowed()
	{
		TwoPages pages;
		DWORD* lpFrame = (DWORD*)pages.readable();
		lpFrame[0] = (DWORD)(UINT_PTR)(lpFrame + 2);
		lpFrame[1] = 0xBBBB0001;

		const EXCEPTION_RECORD record = recordAt(EXCEPTION_ACCESS_VIOLATION, NULL);
		const CONTEXT context = contextAt(0xAAAA0000, 0, (DWORD)(UINT_PTR)lpFrame);
		const QString log = QString::fromStdString(crashFormatLog(record, context, "The game crashed"));
		QVERIFY2(!log.contains("0xBBBB0001"), qPrintable(log));
	}

	// --- The file --------------------------------------------------------------

	// In the temporary folder, as the game's may be read-only, and under a name
	// of its own, so one crash doesn't add to another's log
	void theLogIsWrittenToAFileOfItsOwn()
	{
		const std::string first = crashWriteLog("first log\r\n");
		const std::string second = crashWriteLog("second log\r\n");
		QVERIFY(!first.empty());
		QVERIFY(!second.empty());
		QVERIFY(first != second);

		char szTemp[MAX_PATH] = "";
		GetTempPathA(sizeof(szTemp), szTemp);
		QVERIFY2(QString::fromLocal8Bit(first.c_str()).startsWith(QString::fromLocal8Bit(szTemp), Qt::CaseInsensitive), first.c_str());

		QFile file(QString::fromLocal8Bit(first.c_str()));
		QVERIFY(file.open(QIODevice::ReadOnly));
		QCOMPARE(file.readAll(), QByteArray("first log\r\n"));
		file.close();
		QFile::remove(QString::fromLocal8Bit(first.c_str()));
		QFile::remove(QString::fromLocal8Bit(second.c_str()));
	}
};

QTEST_GUILESS_MAIN(CrashLogTests)
#include "tst_crashlog.moc"
