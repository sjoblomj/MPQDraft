/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_limits.cpp : Tests that the limits on MPQs and plugins are enforced before
// the fixed-size arrays in the game process can overflow.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <string>
#include <vector>
#include "testhelpers.h"
#include "core/PatchLimits.h"
#include "core/PatcherApi.h"
#include "dll/PatcherLimits.h"
#include "sempq/SEMPQCreator.h"

static MPQDRAFTPLUGINMODULE makeModule(BOOL bExecute)
{
	MPQDRAFTPLUGINMODULE module = {};
	module.bExecute = bExecute;
	return module;
}

class LimitTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;
	HMODULE hPatcherDLL = NULL;

	QString createFile(const QString& name) const
	{
		const QString path = QDir::toNativeSeparators(tempDir->path() + "/" + name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test file");
		file.write("x");
		return path;
	}

	// Repeats an option with that number of different existing files
	QStringList repeatedOption(const QString& option, const QString& extension, int count) const
	{
		QStringList arguments;
		for (int i = 0; i < count; i++)
			arguments << option << createFile(QString("file%1.%2").arg(i).arg(extension));
		return arguments;
	}

	// Calls the real patcher with a target that doesn't exist, so that no process
	// can start, whatever the patcher decides.
	BOOL callPatcher(std::vector<std::string> mpqs, const std::vector<MPQDRAFTPLUGINMODULE>& modules) const
	{
		MPQDraftPatcherPtr patcher = (MPQDraftPatcherPtr)GetProcAddress(hPatcherDLL, "MPQDraftPatcher");
		if (!patcher)
			qFatal("MPQDraftPatcher not found");

		std::vector<LPCSTR> mpqPointers;
		for (const std::string& mpq : mpqs)
			mpqPointers.push_back(mpq.c_str());

		const std::string target = QDir::toNativeSeparators(tempDir->path() + "/Missing.exe").toStdString();
		const std::string directory = QDir::toNativeSeparators(tempDir->path()).toStdString();
		std::string commandLine = "\"" + target + "\"";

		STARTUPINFOA si;
		GetStartupInfoA(&si);

		SetLastError(0);
		return patcher(target.c_str(), &commandLine[0], NULL, NULL, FALSE, 0, NULL, directory.c_str(), &si, 0,
			directory.c_str(), target.c_str(), 0, (DWORD)mpqPointers.size(), (DWORD)modules.size(),
			mpqPointers.empty() ? NULL : mpqPointers.data(), modules.empty() ? NULL : modules.data());
	}

private slots:
	void initTestCase()
	{
		const QString path = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/MPQDraftDLL.dll");
		hPatcherDLL = LoadLibraryA(path.toLocal8Bit().constData());
		QVERIFY2(hPatcherDLL, "Could not load the patcher DLL");
	}

	void init()
	{
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
	}

	void cleanup()
	{
		tempDir.reset();
	}

	// --- Command line -------------------------------------------------------

	void patchAcceptsTheMaximumNumberOfMPQs()
	{
		CommandParser parser;
		QVERIFY(parseArguments(parser, QStringList{"patch", "--target", createFile("Game.exe")}
			+ repeatedOption("--mpq", "mpq", MAX_PATCH_MPQS)));
	}

	void patchRejectsTooManyMPQs()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, QStringList{"patch", "--target", createFile("Game.exe")}
			+ repeatedOption("--mpq", "mpq", MAX_PATCH_MPQS + 1)));
		QVERIFY(QString::fromStdString(parser.GetMessage()).contains("Too many MPQs"));
	}

	void patchAcceptsTheMaximumNumberOfPlugins()
	{
		CommandParser parser;
		QVERIFY(parseArguments(parser, QStringList{"patch", "--target", createFile("Game.exe")}
			+ repeatedOption("--plugin", "qdp", MAX_MPQDRAFT_PLUGINS)));
	}

	void patchRejectsTooManyPlugins()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, QStringList{"patch", "--target", createFile("Game.exe")}
			+ repeatedOption("--plugin", "qdp", MAX_MPQDRAFT_PLUGINS + 1)));
		QVERIFY(QString::fromStdString(parser.GetMessage()).contains("Too many plugins"));
	}

	void sempqRejectsTooManyPlugins()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, QStringList{"sempq", "--output", "mod.exe", "--name", "Mod", "--target", "Game.exe"}
			+ repeatedOption("--plugin", "qdp", MAX_MPQDRAFT_PLUGINS + 1)));
		QVERIFY(QString::fromStdString(parser.GetMessage()).contains("Too many plugins"));
	}

	// --- The check itself ---------------------------------------------------

	void limitsAllowTheMaximum()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules(MAX_MPQDRAFT_PLUGINS, makeModule(TRUE));
		QCOMPARE(checkPatchLimits(MAX_PATCH_MPQS, (DWORD)modules.size(), modules.data()), (const char*)NULL);
	}

	void limitsRejectTooManyMPQs()
	{
		QVERIFY(checkPatchLimits(MAX_PATCH_MPQS + 1, 0, NULL) != NULL);
	}

	void limitsRejectTooManyPlugins()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules(MAX_MPQDRAFT_PLUGINS + 1, makeModule(TRUE));
		QVERIFY(checkPatchLimits(0, (DWORD)modules.size(), modules.data()) != NULL);
	}

	// A SEMPQ passes every file embedded in it, including the patcher DLL, so only
	// the modules to execute can be limited here.
	void limitsIgnoreModulesThatAreNotExecuted()
	{
		std::vector<MPQDRAFTPLUGINMODULE> modules(MAX_AUXILIARY_MODULES + 1, makeModule(FALSE));
		QCOMPARE(checkPatchLimits(0, (DWORD)modules.size(), modules.data()), (const char*)NULL);

		for (int i = 0; i < MAX_MPQDRAFT_PLUGINS; i++)
			modules[i].bExecute = TRUE;
		QCOMPARE(checkPatchLimits(0, (DWORD)modules.size(), modules.data()), (const char*)NULL);
	}

	// --- The message when an MPQ can't be loaded ------------------------------

	void anMPQLoadErrorNamesTheMPQAndTheError()
	{
		QCOMPARE(describeMPQLoadError("C:\\Mods\\mod.mpq", 2, "The system cannot find the file specified."),
			std::string("MPQDraft has encountered a fatal error: an MPQ could not be loaded.\n\n"
				"C:\\Mods\\mod.mpq\n\n"
				"The system cannot find the file specified. (error 2)\n\n"
				"The game will now close."));
	}

	// Storm has error codes of its own, which Windows has no text for
	void anMPQLoadErrorWithoutATextGivesTheCode()
	{
		const std::string message = describeMPQLoadError("C:\\mod.mpq", 0x85100083, "");
		QVERIFY2(message.find("C:\\mod.mpq\n\nError 0x85100083\n\n") != std::string::npos, message.c_str());
	}

	// Windows ends its texts with a line break
	void anMPQLoadErrorTrimsTheText()
	{
		const std::string message = describeMPQLoadError("C:\\mod.mpq", 15, "  The system cannot find the drive specified.\r\n");
		QVERIFY2(message.find("\n\nThe system cannot find the drive specified. (error 15)\n\n") != std::string::npos, message.c_str());
	}

	// --- The patcher --------------------------------------------------------

	void patcherRejectsTooManyMPQs()
	{
		const std::vector<std::string> mpqs(MAX_PATCH_MPQS + 1, "C:\\mod.mpq");
		QVERIFY(!callPatcher(mpqs, {}));
		QCOMPARE(GetLastError(), (DWORD)ERROR_INVALID_PARAMETER);
	}

	void patcherRejectsTooManyPlugins()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules(MAX_MPQDRAFT_PLUGINS + 1, makeModule(TRUE));
		QVERIFY(!callPatcher({}, modules));
		QCOMPARE(GetLastError(), (DWORD)ERROR_INVALID_PARAMETER);
	}

	// Shows that the two tests above fail because of the limits, not the missing target
	void patcherPassesTheMaximumOnToStartTheProcess()
	{
		const std::vector<std::string> mpqs(MAX_PATCH_MPQS, "C:\\mod.mpq");
		const std::vector<MPQDRAFTPLUGINMODULE> modules(MAX_MPQDRAFT_PLUGINS, makeModule(TRUE));
		QVERIFY(!callPatcher(mpqs, modules));
		QVERIFY(GetLastError() != ERROR_INVALID_PARAMETER);
	}

	// --- SEMPQ creation -----------------------------------------------------

	void sempqCreatorRejectsTooManyPlugins()
	{
		SEMPQCreationParams params;
		params.outputPath = QDir::toNativeSeparators(tempDir->path() + "/mod.exe").toStdString();
		params.sempqName = "Mod";
		params.useRegistry = false;
		params.targetPath = "C:\\Game.exe";
		params.shuntCount = 0;
		params.flags = 0;
		params.pluginModules.assign(MAX_MPQDRAFT_PLUGINS + 1, makeModule(TRUE));

		SEMPQCreator creator;
		std::string errorMessage;
		QVERIFY(!creator.createSEMPQ(params, nullptr, nullptr, errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage).contains("Too many plugins"), errorMessage.c_str());
		QVERIFY(!QFile::exists(QString::fromStdString(params.outputPath)));
	}
};

QTEST_GUILESS_MAIN(LimitTests)
#include "tst_limits.moc"
