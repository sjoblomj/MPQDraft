/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_patchlaunch.cpp : What a game MPQDraft patches itself is started with
// (patchLaunch in core/GameLauncher.h), as the patch wizard and the command
// line start it, on any system

#include <QtTest>
#include <string>
#include <vector>
#include "core/GameLauncher.h"
#include "core/PatcherFlags.h"
#include "core/PluginLoader.h"

class PatchLaunchTests : public QObject
{
	Q_OBJECT

private slots:
	void theLaunchHasTheTargetTheMPQsAndThePlugins()
	{
		PatchTarget target;
		target.programPath = "C:\\Game\\Launcher.exe";
		target.targetFileName = "Game.exe";
		target.parameters = "-x";
		target.flags = MPQD_EXTENDED_REDIR;
		target.shuntCount = 1;
		MPQDRAFTPLUGINMODULE module = {};
		module.dwComponentID = 7;
		QVERIFY(SetPluginLanguage("sv"));

		const GameLaunch launch = patchLaunch(target, {"low.mpq", "high.mpq"}, {module}, "C:\\Temp\\Patcher.dll");

		// A copy of the patcher for this launch only
		QCOMPARE(launch.patcherDLLPath.str(), std::string("C:\\Temp\\Patcher.dll"));
		QVERIFY(launch.deletePatcherDLL);

		QCOMPARE(launch.programPath.str(), std::string("C:\\Game\\Launcher.exe"));
		QCOMPARE(launch.targetPath.str(), std::string("C:\\Game\\Game.exe"));
		QCOMPARE(launch.parameters, std::string("-x"));
		QCOMPARE(launch.flags, (unsigned int)MPQD_EXTENDED_REDIR);
		QCOMPARE(launch.shuntCount, 1u);

		// Later ones have the higher priority, as given
		QCOMPARE(launch.mpqs.size(), (size_t)2);
		QCOMPARE(launch.mpqs[0].str(), std::string("low.mpq"));
		QCOMPARE(launch.mpqs[1].str(), std::string("high.mpq"));
		QCOMPARE(launch.modules.size(), (size_t)1);
		QCOMPARE((int)launch.modules[0].dwComponentID, 7);

		// The plugins MPQDraft has loaded are told its language, and prepare the game with the host they have
		QCOMPARE(launch.language, std::string("sv"));
		QCOMPARE(launch.host, GetSetupHost());
		QVERIFY(launch.collectReports);
	}
};

QTEST_GUILESS_MAIN(PatchLaunchTests)
#include "tst_patchlaunch.moc"
