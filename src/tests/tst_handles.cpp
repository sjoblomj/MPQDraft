/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.
*/

// tst_handles.cpp : Tests ScopedHandle, which closes a handle when it goes out
// of scope.

#define NOMINMAX
#include <windows.h>
#include "common/ScopedHandle.h"
#include <QtTest>
#include <utility>

class HandleTests : public QObject
{
	Q_OBJECT

private:
	static HANDLE newEvent()
	{
		return CreateEventA(NULL, TRUE, FALSE, NULL);
	}

	static bool isOpen(HANDLE h)
	{
		DWORD dwFlags;
		return GetHandleInformation(h, &dwFlags) != FALSE;
	}

private slots:
	void aHandleIsClosedAtTheEndOfItsScope()
	{
		HANDLE hEvent = newEvent();
		{
			ScopedHandle handle(hEvent);
			QVERIFY(handle.valid());
			QCOMPARE(handle.get(), hEvent);
			QVERIFY(isOpen(hEvent));
		}
		QVERIFY(!isOpen(hEvent));
	}

	void aReleasedHandleStaysOpen()
	{
		HANDLE hEvent = newEvent();
		{
			ScopedHandle handle(hEvent);
			QCOMPARE(handle.release(), hEvent);
			QVERIFY(!handle.valid());
		}
		QVERIFY(isOpen(hEvent));
		CloseHandle(hEvent);
	}

	void resettingClosesTheOldHandle()
	{
		HANDLE hFirst = newEvent(), hSecond = newEvent();
		{
			ScopedHandle handle(hFirst);
			handle.reset(hSecond);
			QVERIFY(!isOpen(hFirst));
			QVERIFY(isOpen(hSecond));
		}
		QVERIFY(!isOpen(hSecond));
	}

	void aMovedHandleIsClosedOnceByItsNewOwner()
	{
		HANDLE hEvent = newEvent();
		{
			ScopedHandle outer;
			{
				ScopedHandle inner(hEvent);
				outer = std::move(inner);
				QVERIFY(!inner.valid());
			}
			QVERIFY(isOpen(hEvent));
		}
		QVERIFY(!isOpen(hEvent));
	}

	// CreateFile fails with one, most other functions with the other
	void neitherFailureValueIsClosed()
	{
		QVERIFY(!ScopedHandle(INVALID_HANDLE_VALUE).valid());
		QVERIFY(!ScopedHandle(NULL).valid());
		QVERIFY(!ScopedHandle().valid());
	}
};

QTEST_GUILESS_MAIN(HandleTests)
#include "tst_handles.moc"
