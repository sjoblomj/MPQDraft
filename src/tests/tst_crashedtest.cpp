/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_crashedtest.cpp : A test program that ends partway, with exit code 0, as
// one that crashed under Wine was seen to. CrashedTestsFail expects ctest to
// count it as failed.

#include <QtTest>
#include <cstdlib>

class CrashedTest : public QObject
{
    Q_OBJECT

private slots:
    void passes()
    {
        QVERIFY(true);
    }

    void endsTheProgramWithoutAnError()
    {
        std::_Exit(0);
    }

    void neverRuns()
    {
        QVERIFY(true);
    }
};

QTEST_GUILESS_MAIN(CrashedTest)
#include "tst_crashedtest.moc"
