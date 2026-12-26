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
#include "tests/testhelpers.h"
#include "core/PatchLimits.h"
#include "core/BuiltInStorm.h"
#include "core/LaunchErrors.h"
#include "core/PatcherApi.h"
#include "core/PatcherFlags.h"
#include "core/PatcherLimits.h"
#include "sempq/SEMPQCreator.h"
#include "tests/testbinaries.h"
#include "common/FunctionCast.h"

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
	PatchResult callPatcher(std::vector<std::string> mpqs, const std::vector<MPQDRAFTPLUGINMODULE>& modules, DWORD dwFlags = 0, DWORD nShuntCount = 0) const
	{
		std::vector<LPCSTR> mpqPointers;
		for (const std::string& mpq : mpqs)
			mpqPointers.push_back(mpq.c_str());

		const std::string target = missingTarget();
		const std::string folder = directory();

		MPQDRAFTPATCHREQUEST request = {};
		request.cbSize = sizeof(request);
		request.lpszProgramPath = target.c_str();
		request.lpszStartFolder = folder.c_str();
		request.dwFlags = dwFlags;
		request.nShuntCount = nShuntCount;
		request.nMPQs = (DWORD)mpqPointers.size();
		request.lplpszMPQs = mpqPointers.empty() ? NULL : mpqPointers.data();
		request.nModules = (DWORD)modules.size();
		request.lpModules = modules.empty() ? NULL : modules.data();
		return callPatcherWith(request);
	}

	// Calls the real patcher with the request as given
	PatchResult callPatcherWith(const MPQDRAFTPATCHREQUEST& request) const
	{
		MPQDraftPatchPtr patcher = FunctionCast<MPQDraftPatchPtr>(GetProcAddress(hPatcherDLL, "MPQDraftPatch"));
		if (!patcher)
			qFatal("MPQDraftPatch not found");

		return patcher(&request);
	}

	// A request for a program that doesn't exist, with the lists as given, any of which may be NULL
	MPQDRAFTPATCHREQUEST requestWith(LPCSTR lpszProgram, DWORD nMPQs, LPCSTR* lplpszMPQs, DWORD nModules, const MPQDRAFTPLUGINMODULE* lpModules) const
	{
		MPQDRAFTPATCHREQUEST request = {};
		request.cbSize = sizeof(request);
		request.lpszProgramPath = lpszProgram;
		request.nMPQs = nMPQs;
		request.lplpszMPQs = lplpszMPQs;
		request.nModules = nModules;
		request.lpModules = lpModules;
		return request;
	}

	std::string missingTarget() const
	{
		return QDir::toNativeSeparators(tempDir->path() + "/Missing.exe").toStdString();
	}

	std::string directory() const
	{
		return QDir::toNativeSeparators(tempDir->path()).toStdString();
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

	// With a shunt count, the game is only patched once it has restarted itself, which without spawning isn't followed
	void patchRejectsNoSpawningWithAShuntCount()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"patch", "--target", createFile("Game.exe"), "--mpq", createFile("mod.mpq"),
			"--no-spawning", "--shunt-count", "1"}));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains("--no-spawning"), parser.GetMessage().c_str());
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains("shunt count"), parser.GetMessage().c_str());
	}

	void patchAcceptsNoSpawningWithoutAShuntCount()
	{
		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch", "--target", createFile("Game.exe"), "--mpq", createFile("mod.mpq"), "--no-spawning"}));
	}

	void patchAcceptsAShuntCountWithSpawning()
	{
		CommandParser parser;
		QVERIFY(parseArguments(parser, {"patch", "--target", createFile("Game.exe"), "--mpq", createFile("mod.mpq"), "--shunt-count", "1"}));
	}

	void sempqRejectsNoSpawningWithAShuntCount()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--target", "Game.exe", "--mpq", createFile("mod.mpq"),
			"--no-spawning", "--shunt-count", "2"}));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains("--no-spawning"), parser.GetMessage().c_str());
	}

	// Hellfire has a shunt count of its own
	void sempqRejectsNoSpawningForAGameWithAShuntCount()
	{
		CommandParser parser;
		QVERIFY(!parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--game", "hellfire", "--mpq", createFile("mod.mpq"),
			"--no-spawning"}));
		QVERIFY2(QString::fromStdString(parser.GetMessage()).contains("--no-spawning"), parser.GetMessage().c_str());
	}

	void sempqAcceptsNoSpawningForAGameWithoutAShuntCount()
	{
		CommandParser parser;
		QVERIFY(parseArguments(parser, {"sempq", "--output", "mod.exe", "--name", "Mod", "--game", "starcraft", "--mpq", createFile("mod.mpq"),
			"--no-spawning"}));
	}

	// --- The check itself ---------------------------------------------------

	void noSpawningWithAShuntCountIsRefused()
	{
		const char* error = checkPatchFlags(MPQD_NO_SPAWNING, 1);
		QVERIFY(error != NULL);
		QVERIFY2(QString(error).contains("shunt count"), error);
	}

	void noSpawningWithoutAShuntCountIsAllowed()
	{
		QCOMPARE(checkPatchFlags(MPQD_NO_SPAWNING, 0), (const char*)NULL);
	}

	void aShuntCountWithSpawningIsAllowed()
	{
		QCOMPARE(checkPatchFlags(MPQD_EXTENDED_REDIR, 1), (const char*)NULL);
	}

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

	// --- What the user is told when the patch fails ---------------------------

	void aSystemErrorHasWindowsTextAndTheCode()
	{
		QCOMPARE(describeSystemError(2, "The system cannot find the file specified."), std::string("The system cannot find the file specified. (error 2)"));
	}

	// Storm has error codes of its own, which Windows has no text for
	void aSystemErrorWithoutATextGivesTheCode()
	{
		QCOMPARE(describeSystemError(0x85100083, ""), std::string("Error 0x85100083"));
		QCOMPARE(describeSystemError(1234, " \r\n"), std::string("Error 1234"));
	}

	// Windows ends its texts with a line break
	void aSystemErrorsTextIsTrimmed()
	{
		QCOMPARE(describeSystemError(15, "  The system cannot find the drive specified.\r\n"), std::string("The system cannot find the drive specified. (error 15)"));
	}

	void anMPQLoadErrorNamesTheMPQAndTheError()
	{
		QCOMPARE(describeMPQLoadError("C:\\Mods\\mod.mpq", 2, "The system cannot find the file specified.\r\n"),
			std::string("An MPQ could not be loaded.\n\n"
				"C:\\Mods\\mod.mpq\n\n"
				"The system cannot find the file specified. (error 2)"));
	}

	void aProgramThatCantBeStartedIsNamedWithTheError()
	{
		QCOMPARE(describeStartError("C:\\Game\\Game.exe", 2, "The system cannot find the file specified.\r\n"),
			std::string("The program could not be started.\n\n"
				"C:\\Game\\Game.exe\n\n"
				"The system cannot find the file specified. (error 2)"));
	}

	// Error 740 is what Windows gives when the program asks for administrator rights and the one starting it hasn't got them
	void aProgramThatNeedsAdministratorRightsSaysWhatToDo()
	{
		const std::string message = describeStartError("C:\\Game\\Game.exe", 740, "The requested operation requires elevation.");
		QVERIFY2(message.find("C:\\Game\\Game.exe") != std::string::npos, message.c_str());
		QVERIFY2(message.find("(error 740)") != std::string::npos, message.c_str());
		QVERIFY2(message.find("as administrator") != std::string::npos, message.c_str());
		const std::string other = describeStartError("C:\\Game\\Game.exe", 5, "Access is denied.");
		QVERIFY2(other.find("administrator") == std::string::npos, other.c_str());
	}

	void a64BitProgramIsSaidToBeOne()
	{
		const std::string message = describe64BitProgram("C:\\Game\\Game.exe");
		QVERIFY2(message.find("C:\\Game\\Game.exe") != std::string::npos, message.c_str());
		QVERIFY2(message.find("64-bit") != std::string::npos, message.c_str());
	}

	void aProgramThePatcherCantGetIntoIsNamedWithTheError()
	{
		const std::string message = describeInjectionError("C:\\Game\\Game.exe", 5, "Access is denied.");
		QVERIFY2(message.find("C:\\Game\\Game.exe") != std::string::npos, message.c_str());
		QVERIFY2(message.find("Access is denied. (error 5)") != std::string::npos, message.c_str());
	}

	void aPluginThatCantBeLoadedIsNamedWithTheError()
	{
		QCOMPARE(describePluginLoadError("Some plugin", "loaded", 126, "The specified module could not be found."),
			std::string("The plugin Some plugin could not be loaded.\n\nThe specified module could not be found. (error 126)"));
		// Not every step has an error of Windows' to give
		QCOMPARE(describePluginLoadError("plugin.qdp", "started", 0, ""), std::string("The plugin plugin.qdp could not be started."));
	}

	void aProgramWithStormBuiltInIsTold_data()
	{
		QTest::addColumn<QByteArray>("contents");
		QTest::addColumn<bool>("builtIn");
		const QByteArray storm = QByteArray("Blizzard_Storm") + '\0' + ".\\SOURCE\\SFILE.CPP" + '\0';
		QTest::newRow("built in") << QByteArray("MZ") + storm << true;
		QTest::newRow("far into a large program") << QByteArray(3000000, '\0') + storm << true;
		QTest::newRow("uses the DLL") << QByteArray("storm.dll") + '\0' + storm << false;
		QTest::newRow("uses the DLL of a beta") << storm + "StormBE.dll" << false;
		// StarEdit has the one, and Warcraft II BNE the other, and both use Storm.dll
		QTest::newRow("only the window class") << QByteArray("Blizzard_Storm") << false;
		QTest::newRow("only the source file") << QByteArray(".\\SOURCE\\SFILE.CPP") << false;
		QTest::newRow("neither") << QByteArray("MZ") << false;
		QTest::newRow("empty") << QByteArray() << false;
	}

	void aProgramWithStormBuiltInIsTold()
	{
		QFETCH(QByteArray, contents);
		QFETCH(bool, builtIn);
		const QString path = createFile("Game.exe");
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		QCOMPARE(file.write(contents), (qint64)contents.size());
		file.close();
		QCOMPARE(hasBuiltInStorm(path.toStdString()), builtIn);
	}

	void aProgramThatCantBeReadIsNotTakenToHaveStormBuiltIn()
	{
		QVERIFY(!hasBuiltInStorm(QDir::toNativeSeparators(tempDir->path() + "/missing.exe").toStdString()));
	}

	// The game ran, but nothing says that anything was patched or what went wrong
	void aGameThatEndedBeforeItWasPatchedIsSaidTo()
	{
		const std::string message = describeNotPatched("C:\\Game\\Game.exe", "C:\\Game\\Game.exe", 0, true, 126);
		QVERIFY2(message.find("before MPQDraft could patch it") != std::string::npos, message.c_str());
		QVERIFY2(message.find("exit code 126") != std::string::npos, message.c_str());
		QVERIFY2(message.find("ecurity software") != std::string::npos, message.c_str());

		const std::string unknown = describeNotPatched("C:\\Game\\Game.exe", "c:\\game\\GAME.EXE", 0, false, 0);
		QVERIFY2(unknown.find("before MPQDraft could patch it") != std::string::npos, unknown.c_str());
		QVERIFY2(unknown.find("exit code") == std::string::npos, unknown.c_str());
	}

	// Diablo II's launcher, say, closed without the game being started from it
	void aGameItsLauncherNeverStartedIsSaidNotToHaveBeenStarted()
	{
		const std::string message = describeNotPatched("C:\\Game\\Launcher.exe", "C:\\Game\\Game.exe", 0, true, 0);
		QVERIFY2(message.find("Nothing was patched") != std::string::npos, message.c_str());
		QVERIFY2(message.find("Launcher.exe") != std::string::npos, message.c_str());
		QVERIFY2(message.find("Game.exe") != std::string::npos, message.c_str());
		QVERIFY2(message.find("before MPQDraft could patch it") == std::string::npos, message.c_str());
		QVERIFY2(message.find("shunt") == std::string::npos, message.c_str());
	}

	// A game that's set to be patched only once it has started itself again, and never did
	void aGameThatNeverRestartedItselfIsSaidToHaveTheWrongShuntCount()
	{
		const std::string message = describeNotPatched("C:\\Game\\Game.exe", "C:\\Game\\Game.exe", 1, true, 0);
		QVERIFY2(message.find("Nothing was patched") != std::string::npos, message.c_str());
		QVERIFY2(message.find("shunt count of 1") != std::string::npos, message.c_str());
		QVERIFY2(message.find("Game.exe") != std::string::npos, message.c_str());
	}

	void anErrorShownInTheGameSaysTheGameWillClose()
	{
		QCOMPARE(gameErrorWindowText("An MPQ could not be loaded."), std::string("An MPQ could not be loaded.\n\nThe game will now close."));
	}

	// --- The patcher --------------------------------------------------------

	void patcherRejectsTooManyMPQs()
	{
		const std::vector<std::string> mpqs(MAX_PATCH_MPQS + 1, "C:\\mod.mpq");
		QCOMPARE(callPatcher(mpqs, {}), PatchResult::InvalidRequest);
	}

	void patcherRejectsTooManyPlugins()
	{
		const std::vector<MPQDRAFTPLUGINMODULE> modules(MAX_MPQDRAFT_PLUGINS + 1, makeModule(TRUE));
		QCOMPARE(callPatcher({}, modules), PatchResult::InvalidRequest);
	}

	void patcherRejectsNoSpawningWithAShuntCount()
	{
		QCOMPARE(callPatcher({"C:\\mod.mpq"}, {}, MPQD_NO_SPAWNING, 1), PatchResult::InvalidRequest);
	}

	// Shows that the test above fails because of the two together, not the missing target
	void patcherPassesNoSpawningAloneOnToStartTheProcess()
	{
		QCOMPARE(callPatcher({"C:\\mod.mpq"}, {}, MPQD_NO_SPAWNING, 0), PatchResult::Failed);
	}

	// Shows that the first two tests fail because of the limits, not the missing target
	void patcherPassesTheMaximumOnToStartTheProcess()
	{
		const std::vector<std::string> mpqs(MAX_PATCH_MPQS, "C:\\mod.mpq");
		const std::vector<MPQDRAFTPLUGINMODULE> modules(MAX_MPQDRAFT_PLUGINS, makeModule(TRUE));
		QCOMPARE(callPatcher(mpqs, modules), PatchResult::Failed);
	}

	// Shows that the tests below fail because of what's missing, not the missing target
	void patcherPassesCompleteArgumentsOnToStartTheProcess()
	{
		LPCSTR mpqs[] = {"C:\\mod.mpq"};
		const MPQDRAFTPLUGINMODULE modules[] = {makeModule(FALSE)};
		const std::string target = missingTarget();
		QCOMPARE(callPatcherWith(requestWith(target.c_str(), 1, mpqs, 1, modules)), PatchResult::Failed);
	}

	void patcherRejectsNoProgram()
	{
		QCOMPARE(callPatcherWith(requestWith(NULL, 0, NULL, 0, NULL)), PatchResult::InvalidRequest);
		QCOMPARE(callPatcherWith(requestWith("", 0, NULL, 0, NULL)), PatchResult::InvalidRequest);
	}

	void patcherRejectsMPQsWithoutTheirNames()
	{
		const std::string target = missingTarget();
		QCOMPARE(callPatcherWith(requestWith(target.c_str(), 1, NULL, 0, NULL)), PatchResult::InvalidRequest);
	}

	void patcherRejectsAnMPQWithoutAName()
	{
		LPCSTR mpqs[] = {"C:\\mod.mpq", NULL};
		const std::string target = missingTarget();
		QCOMPARE(callPatcherWith(requestWith(target.c_str(), 2, mpqs, 0, NULL)), PatchResult::InvalidRequest);
	}

	void patcherRejectsModulesWithoutTheirList()
	{
		const std::string target = missingTarget();
		QCOMPARE(callPatcherWith(requestWith(target.c_str(), 0, NULL, 1, NULL)), PatchResult::InvalidRequest);
	}

	// They'd be cut short in the patch context
	void patcherRejectsAStartFolderThatIsTooLong()
	{
		const std::string target = missingTarget(), folder(MAX_PATH, 'x');
		MPQDRAFTPATCHREQUEST request = requestWith(target.c_str(), 0, NULL, 0, NULL);
		request.lpszStartFolder = folder.c_str();
		QCOMPARE(callPatcherWith(request), PatchResult::InvalidRequest);
	}

	// --- SEMPQ creation -----------------------------------------------------

	void sempqCreatorRejectsTooManyPlugins()
	{
		SEMPQCreationParams params;
		params.outputPath = QDir::toNativeSeparators(tempDir->path() + "/mod.exe").toStdString();
		params.sempqName = "Mod";
		params.target.useRegistry = false;
		params.target.programPath = "C:\\Game.exe";
		params.target.shuntCount = 0;
		params.target.flags = 0;
		params.pluginModules.assign(MAX_MPQDRAFT_PLUGINS + 1, makeModule(TRUE));

		SEMPQCreator creator(testSEMPQBinaries());
		CoreMessage errorMessage;
		QVERIFY(!creator.createSEMPQ(params, nullptr, nullptr, errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("Too many plugins"), errorMessage.text().c_str());
		QVERIFY(!QFile::exists(QString::fromStdString(params.outputPath)));
	}

	// --- SEMPQ name ---------------------------------------------------------

	void sempqNameIsCutWithoutSplittingACharacter_data()
	{
		QTest::addColumn<uint>("codePage");
		QTest::addColumn<QByteArray>("name");
		QTest::addColumn<QByteArray>("expected");

		const QByteArray korean("\xB0\xA1");     // 가 in code page 949
		const QByteArray japanese("\x82\xA0");   // あ in code page 932
		const QByteArray swedish("\xC3\xA4");    // ä in UTF-8

		QTest::newRow("short") << 1252u << QByteArray("My Mod") << QByteArray("My Mod");
		QTest::newRow("single-byte") << 1252u << QByteArray(40, 'a') << QByteArray(31, 'a');
		QTest::newRow("double-byte") << 949u << korean.repeated(16) << korean.repeated(15);
		QTest::newRow("double-byte, odd start") << 949u << "a" + korean.repeated(16) << "a" + korean.repeated(15);
		QTest::newRow("double-byte, exact") << 949u << korean.repeated(15) + "a" << korean.repeated(15) + "a";
		QTest::newRow("Shift-JIS") << 932u << japanese.repeated(16) << japanese.repeated(15);
		QTest::newRow("UTF-8") << 65001u << swedish.repeated(16) << swedish.repeated(15);
	}

	void sempqNameIsCutWithoutSplittingACharacter()
	{
		QFETCH(uint, codePage);
		QFETCH(QByteArray, name);
		QFETCH(QByteArray, expected);

		QCOMPARE(QByteArray::fromStdString(cutSEMPQName(name.toStdString(), codePage)), expected);
	}

	void sempqCreatorRejectsNoSpawningWithAShuntCount()
	{
		SEMPQCreationParams params;
		params.outputPath = QDir::toNativeSeparators(tempDir->path() + "/mod.exe").toStdString();
		params.sempqName = "Mod";
		params.target.useRegistry = false;
		params.target.programPath = "C:\\Game.exe";
		params.target.shuntCount = 1;
		params.target.flags = MPQD_NO_SPAWNING;
		params.pluginModules.assign(1, makeModule(TRUE));

		SEMPQCreator creator(testSEMPQBinaries());
		CoreMessage errorMessage;
		QVERIFY(!creator.createSEMPQ(params, nullptr, nullptr, errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("shunt count"), errorMessage.text().c_str());
		QVERIFY(!QFile::exists(QString::fromStdString(params.outputPath)));
	}
};

QTEST_GUILESS_MAIN(LimitTests)
#include "tst_limits.moc"
