/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_injection.cpp : Tests the steps that put the patcher in a new process,
// where they fail. The process is this program again, which is never let run.
// KernelTests covers the steps where they work, with a game that runs.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <QDir>
#include <string>
#include "common/QInjectDLL.h"
#include "dll/Patcher.h"

class InjectionTests : public QObject
{
	Q_OBJECT

private:
	PROCESS_INFORMATION child = {};
	QByteArray sectionName;

	// Whether anyone still has the section open, once we don't
	bool sectionExists() const
	{
		HANDLE hSection = OpenFileMappingA(FILE_MAP_READ, FALSE, sectionName.constData());
		if (!hSection)
			return false;
		CloseHandle(hSection);
		return true;
	}

	static CONTEXT registersOf(HANDLE hThread)
	{
		CONTEXT context = {};
		context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
		if (!GetThreadContext(hThread, &context))
			qFatal("Could not read the new process's registers");
		return context;
	}

private slots:
	void init()
	{
		const std::string program = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toLocal8Bit().toStdString();
		std::string commandLine = "\"" + program + "\"";
		STARTUPINFOA si = {};
		si.cb = sizeof(si);
		QVERIFY(CreateProcessA(program.c_str(), &commandLine[0], NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, NULL, &si, &child));

		sectionName = QString("MPQDraftInjectionTest_%1").arg(GetCurrentProcessId()).toLocal8Bit();
	}

	void cleanup()
	{
		if (child.hProcess)
		{
			TerminateProcess(child.hProcess, 0);
			WaitForSingleObject(child.hProcess, 5000);
			CloseHandle(child.hThread);
			CloseHandle(child.hProcess);
		}
		memset(&child, 0, sizeof(child));
	}

	// --- The patch's section and its mutex, which the new process is given handles to ---

	void theNewProcessIsGivenHandlesOfItsOwn()
	{
		HANDLE hContext = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, sectionName.constData());
		HANDLE hMutex = CreateMutexA(NULL, FALSE, NULL);
		QVERIFY(hContext && hMutex);

		HANDLE hChildContext = NULL, hChildMutex = NULL;
		QVERIFY(DuplicatePatchContextInChild(child.hProcess, hContext, hMutex, hChildContext, hChildMutex));

		// Ours can go, and the new process keeps the section
		CloseHandle(hContext);
		CloseHandle(hMutex);
		QVERIFY(sectionExists());
	}

	// If it can only be given the first of the two, the first is taken back from
	// it. The handle is the new process's: closing it as one of ours would close
	// whatever of ours happens to have that number.
	void aHandleGivenIsTakenBackWhenTheOtherCannotBeGiven()
	{
		HANDLE hContext = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, sectionName.constData());
		QVERIFY(hContext);
		const HANDLE hNotAMutex = (HANDLE)0x7FFFFFF0;	// No handle of ours

		HANDLE hChildContext = NULL, hChildMutex = NULL;
		QVERIFY(!DuplicatePatchContextInChild(child.hProcess, hContext, hNotAMutex, hChildContext, hChildMutex));

		CloseHandle(hContext);
		QVERIFY2(!sectionExists(), "The new process was left with a handle to the section");
	}

	// --- The loader, which the new process's thread is pointed at ---------------

	void theThreadIsPointedAtTheLoader()
	{
		const CONTEXT before = registersOf(child.hThread);
		QVERIFY(InjectDLLIntoProcessV3(child.hProcess, child.hThread, "C:\\Nothing.dll", NULL, NULL, 0));
		const CONTEXT after = registersOf(child.hThread);
		QVERIFY(after.Eip != before.Eip);
		QVERIFY(after.Esp < before.Esp);
	}

	// The loader returns to where the thread was. If that can't be found out,
	// the thread is left where it was, rather than pointed at a loader with
	// nowhere to return to and no stack.
	void aThreadWhoseRegistersCannotBeReadIsLeftAsItWas()
	{
		const CONTEXT before = registersOf(child.hThread);

		HANDLE hWriteOnly = OpenThread(THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, child.dwThreadId);
		QVERIFY(hWriteOnly);
		CONTEXT unread = {};
		unread.ContextFlags = CONTEXT_CONTROL;
		QVERIFY2(!GetThreadContext(hWriteOnly, &unread), "The registers could be read after all");

		QVERIFY(!InjectDLLIntoProcessV3(child.hProcess, hWriteOnly, "C:\\Nothing.dll", NULL, NULL, 0));
		CloseHandle(hWriteOnly);

		const CONTEXT after = registersOf(child.hThread);
		QCOMPARE((quint32)after.Eip, (quint32)before.Eip);
		QCOMPARE((quint32)after.Esp, (quint32)before.Esp);
	}
};

QTEST_GUILESS_MAIN(InjectionTests)
#include "tst_injection.moc"
