/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_sempq.cpp : Tests what making a SEMPQ does to the files around it: it
// mustn't write over the files it's made from, and a SEMPQ that couldn't be
// finished mustn't replace the file that was there, or be left behind.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
// Before Qt's headers, as Qt's qresource.h uses the same include guard
#include "common/QResource.h"
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QList>
#include <QMap>
#include <QTemporaryDir>
#include <string>
#include <vector>
#include "core/MPQDraftPlugin.h"
#include "sempq/SEMPQCreator.h"
#include "sempq/SEMPQData.h"
#include "tests/testbinaries.h"

class SEMPQTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;

	QString inTemp(const QString& name) const
	{
		return QDir::toNativeSeparators(tempDir->path() + "/" + name);
	}

	QString writeFile(const QString& name, const QByteArray& contents) const
	{
		QFile file(inTemp(name));
		if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size())
			qFatal("Could not create a test file");
		return inTemp(name);
	}

	static QByteArray readFile(const QString& path)
	{
		QFile file(path);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(unreadable)");
	}

	// The creator only checks an MPQ's size
	static QByteArray mpqContents()
	{
		return QByteArray("MPQ\x1a") + QByteArray(200, 'm');
	}

	// A valid icon with one image, 8 bytes long
	static QByteArray iconContents()
	{
		QByteArray icon(6 + 16 + 8, '\0');
		icon[2] = 1;	// An icon, not a cursor
		icon[4] = 1;	// One image
		icon[6 + 8] = 8;	// Its size
		icon[6 + 12] = 6 + 16;	// Where it starts
		return icon;
	}

	// A valid icon with two images, "IMAGE-ONE" and "THE-SECOND-ONE"
	static QByteArray twoImageIconContents()
	{
		const QByteArray images[] = {"IMAGE-ONE", "THE-SECOND-ONE"};
		QByteArray icon(6 + 2 * 16, '\0');
		icon[2] = 1;	// An icon, not a cursor
		icon[4] = 2;	// Two images
		for (int i = 0; i < 2; i++)
		{
			icon[6 + i * 16] = (char)(16 << i);	// Width and height
			icon[6 + i * 16 + 1] = (char)(16 << i);
			icon[6 + i * 16 + 8] = (char)images[i].size();
			icon[6 + i * 16 + 12] = (char)icon.size();	// Where it starts
			icon += images[i];
		}
		return icon;
	}

	// A valid icon with one image of that many bytes
	static QByteArray iconWithImageOfSize(int nImageSize)
	{
		QByteArray icon = iconContents().left(6 + 16);
		const DWORD dwSize = (DWORD)nImageSize;
		memcpy(icon.data() + 6 + 8, &dwSize, sizeof(dwSize));
		return icon + QByteArray(nImageSize, 'i');
	}

	// The memory the process has committed for itself, found by going through its address space, as Wine doesn't count it
	static qint64 privateMemory()
	{
		qint64 nCommitted = 0;
		MEMORY_BASIC_INFORMATION info;
		for (const BYTE* lpAddress = NULL; VirtualQuery(lpAddress, &info, sizeof(info)); lpAddress = (const BYTE*)info.BaseAddress + info.RegionSize)
		{
			if (info.State == MEM_COMMIT && info.Type == MEM_PRIVATE)
				nCommitted += (qint64)info.RegionSize;
			if ((UINT_PTR)info.BaseAddress + info.RegionSize < (UINT_PTR)info.BaseAddress)
				break;
		}
		return nCommitted;
	}

	struct ProgramResource
	{
		int id;
		int language;
		QByteArray data;
	};

	static BOOL CALLBACK addResource(HMODULE hModule, LPCSTR lpszType, LPCSTR lpszName, WORD wLanguage, LONG_PTR lParam)
	{
		HRSRC hResource = FindResourceExA(hModule, lpszType, lpszName, wLanguage);
		HGLOBAL hLoaded = hResource ? LoadResource(hModule, hResource) : NULL;
		ProgramResource resource;
		resource.id = IS_INTRESOURCE(lpszName) ? (int)(UINT_PTR)lpszName : -1;
		resource.language = wLanguage;
		if (hLoaded)
			resource.data = QByteArray((const char*)LockResource(hLoaded), (int)SizeofResource(hModule, hResource));
		((QList<ProgramResource>*)lParam)->append(resource);
		return TRUE;
	}

	static BOOL CALLBACK addResourcesByName(HMODULE hModule, LPCSTR lpszType, LPSTR lpszName, LONG_PTR lParam)
	{
		EnumResourceLanguagesA(hModule, lpszType, lpszName, addResource, lParam);
		return TRUE;
	}

	// What a program has of a kind of resource, in every language
	static QList<ProgramResource> resourcesOf(const QString& path, LPCSTR lpszType)
	{
		QList<ProgramResource> resources;
		HMODULE hProgram = LoadLibraryExA(path.toLocal8Bit().constData(), NULL, LOAD_LIBRARY_AS_DATAFILE);
		if (!hProgram)
			qFatal("Could not read a program's resources");
		EnumResourceNamesA(hProgram, lpszType, addResourcesByName, (LONG_PTR)&resources);
		FreeLibrary(hProgram);
		return resources;
	}

	QStringList filesInTemp() const
	{
		return QDir(tempDir->path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::Name);
	}

	// A SEMPQ for a program picked by its path, with an MPQ
	SEMPQCreationParams paramsFor(const QString& outputPath, const QString& mpqPath) const
	{
		SEMPQCreationParams params;
		params.outputPath = outputPath.toStdString();
		params.sempqName = "Mod";
		params.mpqPath = mpqPath.toStdString();
		params.target.useRegistry = false;
		params.target.valueIsFullPath = false;
		params.target.programPath = "C:\\Game\\Game.exe";
		params.target.shuntCount = 0;
		params.target.flags = 0;
		return params;
	}

	static MPQDRAFTPLUGINMODULE pluginModule(const QString& path)
	{
		MPQDRAFTPLUGINMODULE module = {};
		module.dwComponentID = 0x51440001;
		module.bExecute = TRUE;
		strncpy(module.szModuleFileName, path.toLocal8Bit().constData(), sizeof(module.szModuleFileName) - 1);
		return module;
	}

	static QString besideTests(const QString& relativePath)
	{
		return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/" + relativePath);
	}

	// Runs MPQDraft's command line from the temporary folder, and returns its exit code, or -1 if it didn't end
	// Runs MPQDraft's command line, with its output sent to NUL, as a script's
	// would be sent somewhere. Without that, it's started as from a shortcut,
	// with no output and no terminal, and a command that fails shows what it
	// printed in a message box, whose text is then given in messageBox, and which
	// is closed.
	int runCommandLine(const QString& arguments, bool bOutputSent = true, QString* messageBox = nullptr) const
	{
		std::string commandLine = "\"" + besideTests("MPQDraft.exe").toStdString() + "\" " + arguments.toStdString();

		SECURITY_ATTRIBUTES inheritable = {sizeof(inheritable), NULL, TRUE};
		HANDLE hNul = bOutputSent ? CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable, OPEN_EXISTING, 0, NULL) : INVALID_HANDLE_VALUE;
		STARTUPINFOEXA si = {};
		si.StartupInfo.cb = sizeof(si);
		// What's printed goes to NUL, or, as from a shortcut, nowhere
		si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
		si.StartupInfo.hStdOutput = bOutputSent ? hNul : NULL;
		si.StartupInfo.hStdError = bOutputSent ? hNul : NULL;

		// This test program has a terminal, as ctest gives it one, which MPQDraft
		// would print in. As from a shortcut, its parent is instead one without
		// a terminal: another MPQDraft, which is started suspended, so never runs.
		PROCESS_INFORMATION placeholder = {};
		std::vector<char> attributes;
		if (!bOutputSent)
		{
			std::string placeholderLine = "\"" + besideTests("MPQDraft.exe").toStdString() + "\"";
			SIZE_T cbAttributes = 0;
			InitializeProcThreadAttributeList(NULL, 1, 0, &cbAttributes);
			attributes.resize(cbAttributes);
			si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)attributes.data();
			STARTUPINFOA placeholderSi = {};
			placeholderSi.cb = sizeof(placeholderSi);
			if (!CreateProcessA(NULL, &placeholderLine[0], NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, NULL, &placeholderSi, &placeholder))
				return -1;
			if (!InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &cbAttributes)
				|| !UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PARENT_PROCESS, &placeholder.hProcess, sizeof(placeholder.hProcess), NULL, NULL))
			{
				TerminateProcess(placeholder.hProcess, 1);
				CloseHandle(placeholder.hThread);
				CloseHandle(placeholder.hProcess);
				return -1;
			}
		}

		PROCESS_INFORMATION pi = {};
		const BOOL bStarted = CreateProcessA(NULL, &commandLine[0], NULL, NULL, hNul != INVALID_HANDLE_VALUE,
			bOutputSent ? 0 : EXTENDED_STARTUPINFO_PRESENT, NULL,
			QDir::toNativeSeparators(tempDir->path()).toLocal8Bit().constData(), &si.StartupInfo, &pi);
		if (hNul != INVALID_HANDLE_VALUE)
			CloseHandle(hNul);
		if (!bOutputSent)
		{
			DeleteProcThreadAttributeList(si.lpAttributeList);
			TerminateProcess(placeholder.hProcess, 1);
			CloseHandle(placeholder.hThread);
			CloseHandle(placeholder.hProcess);
		}
		if (!bStarted)
			return -1;

		bool bEnded = false;
		for (const DWORD dwStart = GetTickCount(); !bEnded && GetTickCount() - dwStart < 30000;)
		{
			bEnded = WaitForSingleObject(pi.hProcess, 200) == WAIT_OBJECT_0;
			for (HWND hWindow = FindWindowExA(NULL, NULL, "#32770", NULL); !bEnded && hWindow; hWindow = FindWindowExA(NULL, hWindow, "#32770", NULL))
			{
				DWORD dwOwner = 0;
				GetWindowThreadProcessId(hWindow, &dwOwner);
				if (dwOwner != pi.dwProcessId || !IsWindowVisible(hWindow))
					continue;
				for (HWND hChild = GetWindow(hWindow, GW_CHILD); hChild; hChild = GetWindow(hChild, GW_HWNDNEXT))
				{
					char szText[4096] = "";
					GetWindowTextA(hChild, szText, sizeof(szText));
					if (messageBox && szText[0])
						*messageBox += QString::fromLocal8Bit(szText) + "|";
				}
				PostMessageA(hWindow, WM_CLOSE, 0, 0);
			}
		}
		if (!bEnded)
			TerminateProcess(pi.hProcess, 1);
		DWORD dwExitCode = 0;
		GetExitCodeProcess(pi.hProcess, &dwExitCode);
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		return bEnded ? (int)dwExitCode : -1;
	}

	// The command for a SEMPQ of mod.mpq, saved as mod.exe
	static QString sempqCommand()
	{
		return "sempq --output mod.exe --mpq mod.mpq --name Mod --target C:\\Game\\Game.exe";
	}

	// The settings a SEMPQ was made with, as its stub reads them
	static QByteArray stubDataOf(const QString& sempqPath)
	{
		QByteArray data;
		HMODULE hSEMPQ = LoadLibraryExA(sempqPath.toLocal8Bit().constData(), NULL, LOAD_LIBRARY_AS_DATAFILE);
		if (!hSEMPQ)
			return data;
		HRSRC hResource = FindResourceA(hSEMPQ, "STUBDATA", "BIN");
		HGLOBAL hLoaded = hResource ? LoadResource(hSEMPQ, hResource) : NULL;
		if (hLoaded)
			data = QByteArray((const char*)LockResource(hLoaded), (int)SizeofResource(hSEMPQ, hResource));
		FreeLibrary(hSEMPQ);
		return data;
	}

	// Leaves that byte in memory that's been used and freed, of the sizes a SEMPQ's settings can have
	static void leaveInFreedMemory(BYTE byFill)
	{
		for (size_t nSize = 16; nSize <= STUBDATASIZE; nSize += 4)
		{
			BYTE* lpBlock = new BYTE[nSize];
			memset(lpBlock, byFill, nSize);
			// Looked at, so that the compiler doesn't leave the block out
			if (lpBlock[nSize - 1] == byFill)
				delete [] lpBlock;
		}
	}

	static bool create(const SEMPQCreationParams& params, CoreMessage& errorMessage, CancellationCheck cancellationCheck = nullptr)
	{
		SEMPQCreator creator(testSEMPQBinaries());
		return creator.createSEMPQ(params, nullptr, cancellationCheck, errorMessage);
	}

private slots:
	// The creator doesn't know where the stub and the patcher come from: MPQDraft has them as
	// resources, and the tests as files beside them
	void theStubAndThePatcherComeFromWhereTheCreatorIsTold()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		const QByteArray stub = readFile(QString::fromStdString(besideTestsPath("MPQStub.exe")));
		std::vector<std::string> written;
		SEMPQBinaries binaries = testSEMPQBinaries();
		const SEMPQBinaries files = binaries;
		binaries.writeStub = [&](const std::string& path) { written.push_back("stub"); return files.writeStub(path); };
		binaries.writePatcherDLL = [&](const std::string& path) { written.push_back("patcher"); return files.writePatcherDLL(path); };

		CoreMessage errorMessage;
		QVERIFY2(SEMPQCreator(binaries).createSEMPQ(paramsFor(inTemp("mod.exe"), mpq), nullptr, nullptr, errorMessage), errorMessage.text().c_str());
		QCOMPARE(written, std::vector<std::string>({"stub", "patcher"}));
		// The stub is the start of the SEMPQ, up to its settings
		QCOMPARE(readFile(inTemp("mod.exe")).left(512), stub.left(512));
		QVERIFY(isSEMPQFile(inTemp("mod.exe").toStdString()));
	}

	void aStubThatCannotBeWrittenGivesAnError()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		SEMPQBinaries binaries = testSEMPQBinaries();
		binaries.writeStub = [](const std::string&) { return false; };

		CoreMessage errorMessage;
		QVERIFY(!SEMPQCreator(binaries).createSEMPQ(paramsFor(inTemp("mod.exe"), mpq), nullptr, nullptr, errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("mod.exe"), errorMessage.text().c_str());
		QCOMPARE(filesInTemp(), QStringList({"mod.mpq"}));
	}

	void aPatcherThatCannotBeWrittenGivesAnError()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		SEMPQBinaries binaries = testSEMPQBinaries();
		binaries.writePatcherDLL = [](const std::string&) { return false; };

		CoreMessage errorMessage;
		QVERIFY(!SEMPQCreator(binaries).createSEMPQ(paramsFor(inTemp("mod.exe"), mpq), nullptr, nullptr, errorMessage));
		QVERIFY2(errorMessage.code == CoreMessageCode::CantExtractPatcher, errorMessage.text().c_str());
		QCOMPARE(filesInTemp(), QStringList({"mod.mpq"}));
	}

	void initTestCase()
	{
		// The SEMPQ creator keeps a list of temporary files, as MPQDraft does
		QResourceInitialize();
	}

	void cleanupTestCase()
	{
		DeleteTemporaryFiles();
		QResourceDestroy();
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

	// --- A SEMPQ that's made ------------------------------------------------

	void aSEMPQIsAProgramWithTheMPQAtItsEnd()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		CoreMessage errorMessage;
		QVERIFY2(create(paramsFor(inTemp("mod.exe"), mpq), errorMessage), errorMessage.text().c_str());

		const QByteArray sempq = readFile(inTemp("mod.exe"));
		QVERIFY(sempq.startsWith("MZ"));
		QVERIFY(sempq.endsWith(mpqContents()));
		QCOMPARE(readFile(mpq), mpqContents());
	}

	// Its settings have parts that aren't used, and those must be empty rather
	// than whatever was in MPQDraft's memory
	void aSEMPQsSettingsHaveNothingLeftFromMemory()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		CoreMessage errorMessage;

		leaveInFreedMemory(0xCD);
		QVERIFY2(create(paramsFor(inTemp("first.exe"), mpq), errorMessage), errorMessage.text().c_str());
		leaveInFreedMemory(0x5A);
		QVERIFY2(create(paramsFor(inTemp("second.exe"), mpq), errorMessage), errorMessage.text().c_str());

		const QByteArray first = stubDataOf(inTemp("first.exe")), second = stubDataOf(inTemp("second.exe"));
		StubSettings settings;
		QVERIFY(unpackStubData(first.constData(), (size_t)first.size(), settings));
		QVERIFY(!settings.valueIsFileName);
		// The icon's field, which isn't used
		QCOMPARE(first.mid(STUB_TARGET_OFFSET + 36, 4), QByteArray(4, '\0'));

		// The same settings give the same bytes. The first four are the time it was made.
		QCOMPARE(first.mid(4).toHex(), second.mid(4).toHex());
	}

	void makingASEMPQLeavesNothingElseInItsFolder()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		CoreMessage errorMessage;
		QVERIFY2(create(paramsFor(inTemp("mod.exe"), mpq), errorMessage), errorMessage.text().c_str());
		QCOMPARE(filesInTemp(), QStringList({"mod.exe", "mod.mpq"}));
	}

	void aSEMPQReplacesTheFileThatWasThere()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		writeFile("mod.exe", "the old one");
		CoreMessage errorMessage;
		QVERIFY2(create(paramsFor(inTemp("mod.exe"), mpq), errorMessage), errorMessage.text().c_str());
		QVERIFY(readFile(inTemp("mod.exe")).startsWith("MZ"));
		QCOMPARE(filesInTemp(), QStringList({"mod.exe", "mod.mpq"}));
	}

	// The icon is written into the SEMPQ before it has its own name
	void aSEMPQWithAnIconIsMade()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		const QString icon = writeFile("mod.ico", iconContents());
		SEMPQCreationParams params = paramsFor(inTemp("mod.exe"), mpq);
		params.iconPath = icon.toStdString();

		CoreMessage errorMessage;
		QVERIFY2(create(params, errorMessage), errorMessage.text().c_str());
		QVERIFY(readFile(inTemp("mod.exe")).endsWith(mpqContents()));
		QCOMPARE(filesInTemp(), QStringList({"mod.exe", "mod.ico", "mod.mpq"}));
	}

	// Making a SEMPQ with an icon used to keep a copy of the icon in memory
	void makingSEMPQsWithAnIconDoesNotUseUpMemory()
	{
		const int nImageSize = 4 * 1024 * 1024, nSEMPQs = 10;
		const QString mpq = writeFile("mod.mpq", mpqContents());
		SEMPQCreationParams params = paramsFor(inTemp("mod.exe"), mpq);
		params.iconPath = writeFile("mod.ico", iconWithImageOfSize(nImageSize)).toStdString();

		// Once first, so that what's kept from then on, such as the heap's own room, doesn't count
		CoreMessage errorMessage;
		QVERIFY2(create(params, errorMessage), errorMessage.text().c_str());
		const qint64 nBefore = privateMemory();
		for (int i = 0; i < nSEMPQs; i++)
			QVERIFY2(create(params, errorMessage), errorMessage.text().c_str());
		const qint64 nGrowth = privateMemory() - nBefore;

		QVERIFY2(nGrowth < (qint64)nImageSize * nSEMPQs / 2, QByteArray::number(nGrowth).constData());
	}

	void aSEMPQWithoutAnIconHasTheStubsOwn()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		CoreMessage errorMessage;
		QVERIFY2(create(paramsFor(inTemp("mod.exe"), mpq), errorMessage), errorMessage.text().c_str());

		QCOMPARE(resourcesOf(inTemp("mod.exe"), MAKEINTRESOURCEA(14) /* RT_GROUP_ICON */).size(), 1);
		QCOMPARE(resourcesOf(inTemp("mod.exe"), MAKEINTRESOURCEA(3) /* RT_ICON */).size(), 1);
	}

	// Windows shows the first icon a program has, and picks its images by their
	// numbers, and then by language. The stub's own icon and its image have to
	// go, or which of the two is shown depends on their numbers and on the
	// language Windows is in.
	void aSEMPQsIconReplacesTheStubsOwn()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		const QString icon = writeFile("mod.ico", twoImageIconContents());
		SEMPQCreationParams params = paramsFor(inTemp("mod.exe"), mpq);
		params.iconPath = icon.toStdString();

		CoreMessage errorMessage;
		QVERIFY2(create(params, errorMessage), errorMessage.text().c_str());

		const QList<ProgramResource> groups = resourcesOf(inTemp("mod.exe"), MAKEINTRESOURCEA(14) /* RT_GROUP_ICON */);
		const QList<ProgramResource> images = resourcesOf(inTemp("mod.exe"), MAKEINTRESOURCEA(3) /* RT_ICON */);
		QCOMPARE(groups.size(), 1);
		QCOMPARE(images.size(), 2);

		// The icon lists its two images by their numbers, in its last two bytes for each, of 14
		const QByteArray group = groups[0].data;
		QCOMPARE(group.size(), 6 + 2 * 14);
		QCOMPARE((int)group[4], 2);
		QMap<int, QByteArray> imageByID;
		for (const ProgramResource& image : images)
			imageByID[image.id] = image.data;
		QCOMPARE(imageByID.value((uchar)group[6 + 12]), QByteArray("IMAGE-ONE"));
		QCOMPARE(imageByID.value((uchar)group[6 + 14 + 12]), QByteArray("THE-SECOND-ONE"));
	}

	// A SEMPQ's stub unpacks each file by the plugin's number and the file's, so
	// of two with the same numbers, the second would get the first one's contents
	void aSEMPQCannotHaveTwoPluginFilesWithTheSameNumbers()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		SEMPQCreationParams params = paramsFor(inTemp("mod.exe"), mpq);
		params.pluginModules.push_back(pluginModule(writeFile("plugin.qdp", "the plugin")));
		for (const char* lpszName : {"first.dat", "second.dat"})
		{
			MPQDRAFTPLUGINMODULE module = pluginModule(writeFile(lpszName, lpszName));
			module.dwModuleID = 7;
			module.bExecute = FALSE;
			params.pluginModules.push_back(module);
		}

		CoreMessage errorMessage;
		QVERIFY(!create(params, errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("same number"), errorMessage.text().c_str());
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("first.dat") && QString::fromStdString(errorMessage.text()).contains("second.dat"), errorMessage.text().c_str());
		QVERIFY(!QFile::exists(inTemp("mod.exe")));
	}

	// The same file number under two plugins is two different files
	void twoPluginsFilesCanHaveTheSameFileNumber()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		SEMPQCreationParams params = paramsFor(inTemp("mod.exe"), mpq);
		MPQDRAFTPLUGINMODULE first = pluginModule(writeFile("first.qdp", "one plugin"));
		MPQDRAFTPLUGINMODULE second = pluginModule(writeFile("second.qdp", "another plugin"));
		second.dwComponentID = first.dwComponentID + 1;
		params.pluginModules = {first, second};

		CoreMessage errorMessage;
		QVERIFY2(create(params, errorMessage), errorMessage.text().c_str());
	}

	// --- A SEMPQ that would be written over what it's made from --------------

	void theSEMPQCannotBeWrittenOverItsMPQ_data()
	{
		QTest::addColumn<QString>("outputName");

		QTest::newRow("the same path") << "mod.mpq";
		QTest::newRow("in other letter case") << "MOD.MPQ";
		QTest::newRow("through its own folder") << ".\\mod.mpq";
		// %1 is the folder's own name
		QTest::newRow("through the folder above") << "..\\%1\\mod.mpq";
	}

	void theSEMPQCannotBeWrittenOverItsMPQ()
	{
		QFETCH(QString, outputName);
		if (outputName.contains("%1"))
			outputName = outputName.arg(QDir(tempDir->path()).dirName());

		const QString mpq = writeFile("mod.mpq", mpqContents());
		CoreMessage errorMessage;
		QVERIFY(!create(paramsFor(inTemp(outputName), mpq), errorMessage));
		QCOMPARE(readFile(mpq), mpqContents());
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("mod.mpq", Qt::CaseInsensitive), errorMessage.text().c_str());
		QCOMPARE(filesInTemp(), QStringList({"mod.mpq"}));
	}

	void theSEMPQCannotBeWrittenOverAHardLinkToItsMPQ()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		if (!CreateHardLinkA(inTemp("link.exe").toLocal8Bit().constData(), mpq.toLocal8Bit().constData(), NULL))
			QSKIP("Hard links can't be made here");

		CoreMessage errorMessage;
		QVERIFY(!create(paramsFor(inTemp("link.exe"), mpq), errorMessage));
		QCOMPARE(readFile(mpq), mpqContents());
	}

	void theSEMPQCannotBeWrittenOverItsIcon()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		const QString icon = writeFile("mod.ico", iconContents());
		SEMPQCreationParams params = paramsFor(icon, mpq);
		params.iconPath = icon.toStdString();

		CoreMessage errorMessage;
		QVERIFY(!create(params, errorMessage));
		QCOMPARE(readFile(icon), iconContents());
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("mod.ico"), errorMessage.text().c_str());
	}

	void theSEMPQCannotBeWrittenOverAPluginsFile()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		const QString plugin = writeFile("plugin.qdp", "a plugin");
		const QString data = writeFile("plugin.dat", "its data");
		SEMPQCreationParams params = paramsFor(data, mpq);
		params.pluginModules.push_back(pluginModule(plugin));
		MPQDRAFTPLUGINMODULE dataModule = pluginModule(data);
		dataModule.dwModuleID = 1;
		dataModule.bExecute = FALSE;
		params.pluginModules.push_back(dataModule);

		CoreMessage errorMessage;
		QVERIFY(!create(params, errorMessage));
		QCOMPARE(readFile(data), QByteArray("its data"));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("plugin.dat"), errorMessage.text().c_str());
	}

	// The game would be replaced by a SEMPQ that starts itself
	void theSEMPQCannotBeWrittenOverTheProgramItStarts()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		const QString game = writeFile("Game.exe", "the game");
		SEMPQCreationParams params = paramsFor(game, mpq);
		params.target.programPath = game.toStdString();

		CoreMessage errorMessage;
		QVERIFY(!create(params, errorMessage));
		QCOMPARE(readFile(game), QByteArray("the game"));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("Game.exe"), errorMessage.text().c_str());
	}

	// Through MPQDraft's command line, from the MPQ's folder
	void theCommandLineRefusesToWriteTheSEMPQOverItsMPQ()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		QCOMPARE(runCommandLine("sempq --output mod.mpq --mpq mod.mpq --name Mod --target C:\\Game\\Game.exe --overwrite"), 1);
		QCOMPARE(readFile(mpq), mpqContents());
		QCOMPARE(filesInTemp(), QStringList({"mod.mpq"}));
	}

	// A file that just has the same name elsewhere is another file
	void aSEMPQCanHaveTheNameOfItsMPQInAnotherFolder()
	{
		QVERIFY(QDir(tempDir->path()).mkdir("out"));
		const QString mpq = writeFile("mod.exe", mpqContents());
		CoreMessage errorMessage;
		QVERIFY2(create(paramsFor(inTemp("out/mod.exe"), mpq), errorMessage), errorMessage.text().c_str());
		QVERIFY(readFile(inTemp("out/mod.exe")).startsWith("MZ"));
		QCOMPARE(readFile(mpq), mpqContents());
	}

	// --- Telling a SEMPQ from other files ------------------------------------

	void aSEMPQIsToldFromOtherFiles()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		CoreMessage errorMessage;
		QVERIFY2(create(paramsFor(inTemp("mod.exe"), mpq), errorMessage), errorMessage.text().c_str());

		QVERIFY(isSEMPQFile(inTemp("mod.exe").toStdString()));
		QVERIFY(!isSEMPQFile(mpq.toStdString()));
		QVERIFY(!isSEMPQFile(writeFile("notes.txt", "some notes").toStdString()));
		QVERIFY(!isSEMPQFile(writeFile("empty.exe", "").toStdString()));
		QVERIFY(!isSEMPQFile(inTemp("missing.exe").toStdString()));
		QVERIFY(!isSEMPQFile(QDir::toNativeSeparators(tempDir->path()).toStdString()));
		// Another program, and MPQDraft itself, which has the SEMPQ's program inside it
		QVERIFY(!isSEMPQFile(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdString()));
		QVERIFY(!isSEMPQFile(besideTests("MPQDraft.exe").toStdString()));
	}

	// --- Replacing a file from the command line, which can't ask -------------

	// As when a mod's SEMPQ is made again after a change
	// As when it's started from a shortcut: what it would have printed isn't lost
	void theCommandLineShowsWhyItFailedWhenItsOutputHasNowhereToGo()
	{
		QString messageBox;
		QCOMPARE(runCommandLine("sempq --output mod.exe --name Mod --target C:\\Game\\Game.exe", false, &messageBox), 1);
		QVERIFY2(messageBox.contains("--mpq") || messageBox.contains("plugin"), qPrintable(messageBox));
	}

	void theCommandLineReplacesASEMPQ()
	{
		writeFile("mod.mpq", mpqContents());
		QCOMPARE(runCommandLine(sempqCommand()), 0);
		QVERIFY(readFile(inTemp("mod.exe")).endsWith(mpqContents()));

		const QByteArray changed = mpqContents() + "changed";
		writeFile("mod.mpq", changed);
		QCOMPARE(runCommandLine(sempqCommand()), 0);
		QVERIFY(readFile(inTemp("mod.exe")).endsWith(changed));
	}

	void theCommandLineDoesNotReplaceAFileThatIsNotASEMPQ()
	{
		writeFile("mod.mpq", mpqContents());
		writeFile("mod.exe", "something else");
		QCOMPARE(runCommandLine(sempqCommand()), 1);
		QCOMPARE(readFile(inTemp("mod.exe")), QByteArray("something else"));
		QCOMPARE(filesInTemp(), QStringList({"mod.exe", "mod.mpq"}));
	}

	// Such as the game itself, which a SEMPQ for a game from the list isn't compared with
	void theCommandLineDoesNotReplaceAnotherProgram()
	{
		writeFile("mod.mpq", mpqContents());
		const QByteArray program = readFile(QCoreApplication::applicationFilePath());
		writeFile("mod.exe", program);
		QCOMPARE(runCommandLine(sempqCommand()), 1);
		QCOMPARE(readFile(inTemp("mod.exe")), program);
	}

	void withOverwriteTheCommandLineReplacesAnyFile()
	{
		writeFile("mod.mpq", mpqContents());
		writeFile("mod.exe", "something else");
		QCOMPARE(runCommandLine(sempqCommand() + " --overwrite"), 0);
		QVERIFY(readFile(inTemp("mod.exe")).startsWith("MZ"));
		QVERIFY(readFile(inTemp("mod.exe")).endsWith(mpqContents()));
	}

	void overwriteIsNotNeededForANewFile()
	{
		writeFile("mod.mpq", mpqContents());
		QCOMPARE(runCommandLine(sempqCommand() + " --overwrite"), 0);
		QVERIFY(readFile(inTemp("mod.exe")).endsWith(mpqContents()));
	}

	// --- A SEMPQ that can't be finished --------------------------------------

	// The MPQ is the last thing written, and one this small is refused then
	void aSEMPQThatFailsLeavesNoFile()
	{
		const QString mpq = writeFile("mod.mpq", "too small");
		CoreMessage errorMessage;
		QVERIFY(!create(paramsFor(inTemp("mod.exe"), mpq), errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("too small"), errorMessage.text().c_str());
		QCOMPARE(filesInTemp(), QStringList({"mod.mpq"}));
	}

	// Its size would be cut to 32 bits, and the SEMPQ made with part of it.
	// The file is sparse, so it takes no room.
	void anMPQOf4GBOrMoreIsRefused()
	{
		const QString mpq = writeFile("big.mpq", "MPQ");
		QFile file(mpq);
		QVERIFY(file.resize(Q_INT64_C(0x100000000) + 1024));
		CoreMessage errorMessage;
		QVERIFY(!create(paramsFor(inTemp("mod.exe"), mpq), errorMessage));
		QCOMPARE(errorMessage.code, CoreMessageCode::MPQTooLarge);
		QCOMPARE(filesInTemp(), QStringList({"big.mpq"}));
	}

	void aSEMPQThatFailsLeavesTheFileThatWasThere()
	{
		const QString mpq = writeFile("mod.mpq", "too small");
		writeFile("mod.exe", "the old one");
		CoreMessage errorMessage;
		QVERIFY(!create(paramsFor(inTemp("mod.exe"), mpq), errorMessage));
		QCOMPARE(readFile(inTemp("mod.exe")), QByteArray("the old one"));
		QCOMPARE(filesInTemp(), QStringList({"mod.exe", "mod.mpq"}));
	}

	void aSEMPQWhosePluginIsMissingLeavesTheFileThatWasThere()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		writeFile("mod.exe", "the old one");
		SEMPQCreationParams params = paramsFor(inTemp("mod.exe"), mpq);
		params.pluginModules.push_back(pluginModule(inTemp("missing.qdp")));

		CoreMessage errorMessage;
		QVERIFY(!create(params, errorMessage));
		QCOMPARE(readFile(inTemp("mod.exe")), QByteArray("the old one"));
		QCOMPARE(filesInTemp(), QStringList({"mod.exe", "mod.mpq"}));
	}

	void aCancelledSEMPQLeavesNoFile()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		CoreMessage errorMessage;
		QVERIFY(!create(paramsFor(inTemp("mod.exe"), mpq), errorMessage, []() { return true; }));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("cancelled"), errorMessage.text().c_str());
		QCOMPARE(filesInTemp(), QStringList({"mod.mpq"}));
	}

	void aCancelledSEMPQLeavesTheFileThatWasThere()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		writeFile("mod.exe", "the old one");
		CoreMessage errorMessage;
		QVERIFY(!create(paramsFor(inTemp("mod.exe"), mpq), errorMessage, []() { return true; }));
		QCOMPARE(readFile(inTemp("mod.exe")), QByteArray("the old one"));
		QCOMPARE(filesInTemp(), QStringList({"mod.exe", "mod.mpq"}));
	}

	// Locks the EFS header of the SEMPQ being made, from another handle, so it
	// can't be written when the plugins' files have been added. Returns the
	// handle, or INVALID_HANDLE_VALUE if there's no SEMPQ with a header yet.
	HANDLE lockEFSHeaderOfUnfinishedSEMPQ() const
	{
		const QStringList known = {"mod.mpq", "plugin.qdp"};
		for (const QString& name : filesInTemp())
		{
			if (known.contains(name))
				continue;
			HANDLE hFile = CreateFileA(inTemp(name).toLocal8Bit().constData(), GENERIC_READ,
				FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
			if (hFile == INVALID_HANDLE_VALUE)
				continue;
			const QByteArray contents = readFile(inTemp(name));
			for (int nOffset = 0; nOffset + 4 <= contents.size(); nOffset += 512)
			{
				if (contents.mid(nOffset, 4) == QByteArray("EFS ") && LockFile(hFile, nOffset, 0, 16, 0))
					return hFile;
			}
			CloseHandle(hFile);
		}
		return INVALID_HANDLE_VALUE;
	}

	// Whether a locked part of a file can't be written through another handle.
	// Windows makes sure of it, and Wine doesn't.
	bool locksStopWrites() const
	{
		const QString path = writeFile("lock.test", QByteArray(16, 'x'));
		HANDLE hWriter = CreateFileA(path.toLocal8Bit().constData(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
		HANDLE hLocker = CreateFileA(path.toLocal8Bit().constData(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
		DWORD nWritten = 0;
		const bool bStopped = hWriter != INVALID_HANDLE_VALUE && hLocker != INVALID_HANDLE_VALUE
			&& LockFile(hLocker, 0, 0, 16, 0) && !WriteFile(hWriter, "y", 1, &nWritten, NULL);
		CloseHandle(hWriter);
		CloseHandle(hLocker);
		QFile::remove(path);
		return bStopped;
	}

	// Such as when the disk is full. The SEMPQ couldn't find its plugins.
	void aSEMPQWhosePluginsCannotBeListedFails()
	{
		if (!locksStopWrites())
			QSKIP("File locks don't stop writes here, as under Wine");

		const QString mpq = writeFile("mod.mpq", mpqContents());
		writeFile("mod.exe", "the old one");
		SEMPQCreationParams params = paramsFor(inTemp("mod.exe"), mpq);
		params.pluginModules.push_back(pluginModule(writeFile("plugin.qdp", "the plugin")));

		// Locked while the plugins' files are added, and let go once they're done
		HANDLE hLocked = INVALID_HANDLE_VALUE;
		bool bWasLocked = false;
		CoreMessage errorMessage;
		SEMPQCreator creator(testSEMPQBinaries());
		const bool bCreated = creator.createSEMPQ(params,
			[&](int, const std::string& status) {
				const bool bPlugins = status.find("Plugins") != std::string::npos;
				if (bPlugins && !bWasLocked)
				{
					hLocked = lockEFSHeaderOfUnfinishedSEMPQ();
					bWasLocked = hLocked != INVALID_HANDLE_VALUE;
				}
				else if (!bPlugins && hLocked != INVALID_HANDLE_VALUE)
				{
					CloseHandle(hLocked);
					hLocked = INVALID_HANDLE_VALUE;
				}
			}, nullptr, errorMessage);
		if (hLocked != INVALID_HANDLE_VALUE)
			CloseHandle(hLocked);

		QVERIFY(bWasLocked);
		QVERIFY(!bCreated);
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("plugins"), errorMessage.text().c_str());
		QCOMPARE(readFile(inTemp("mod.exe")), QByteArray("the old one"));
		QCOMPARE(filesInTemp(), QStringList({"mod.exe", "mod.mpq", "plugin.qdp"}));
	}

	// The wizard redraws its whole log for each report, so a large MPQ, written
	// 256 KB at a time, mustn't report the same percentage over and over
	void aLargeMPQReportsEachPercentageOnce()
	{
		const QString mpq = writeFile("mod.mpq", QByteArray("MPQ\x1a") + QByteArray(30 * 1024 * 1024, 'm'));
		std::vector<int> mpqProgress;
		CoreMessage errorMessage;
		SEMPQCreator creator(testSEMPQBinaries());
		QVERIFY2(creator.createSEMPQ(paramsFor(inTemp("mod.exe"), mpq),
			[&](int progress, const std::string& text) { if (text.find("MPQ Data") != std::string::npos) mpqProgress.push_back(progress); },
			nullptr, errorMessage), errorMessage.text().c_str());

		QVERIFY(mpqProgress.size() > 1);
		for (size_t i = 1; i < mpqProgress.size(); i++)
			QVERIFY2(mpqProgress[i] > mpqProgress[i - 1], qPrintable(QString("%1 after %2").arg(mpqProgress[i]).arg(mpqProgress[i - 1])));
		QCOMPARE(mpqProgress.back(), (int)SEMPQCreator::WRITE_FINISHED);
	}

	// Such as a SEMPQ that's running. Found out before anything is written.
	void aFileThatCannotBeReplacedGivesAnErrorNamingIt()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		writeFile("mod.exe", "the old one");
		HANDLE hInUse = CreateFileA(inTemp("mod.exe").toLocal8Bit().constData(), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
		QVERIFY(hInUse != INVALID_HANDLE_VALUE);

		CoreMessage errorMessage;
		bool bProgressReported = false;
		SEMPQCreator creator(testSEMPQBinaries());
		const bool bCreated = creator.createSEMPQ(paramsFor(inTemp("mod.exe"), mpq),
			[&](int, const std::string&) { bProgressReported = true; }, nullptr, errorMessage);
		CloseHandle(hInUse);

		QVERIFY(!bCreated);
		QVERIFY(!bProgressReported);
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("mod.exe"), errorMessage.text().c_str());
		QCOMPARE(readFile(inTemp("mod.exe")), QByteArray("the old one"));
		QCOMPARE(filesInTemp(), QStringList({"mod.exe", "mod.mpq"}));
	}

	// They share the stub's room with the target and the registry entry
	void parametersTooLongForTheSEMPQGiveAnErrorOfTheirOwn()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		SEMPQCreationParams params = paramsFor(inTemp("mod.exe"), mpq);
		params.target.parameters = std::string(1000, 'x');
		CoreMessage errorMessage;
		QVERIFY(!create(params, errorMessage));
		const QString text = QString::fromStdString(errorMessage.text());
		QVERIFY2(!text.contains("Internal error") && text.contains("parameters"), qPrintable(text));
		QCOMPARE(filesInTemp(), QStringList({"mod.mpq"}));

		params.target.parameters = std::string(800, 'x');
		QVERIFY2(create(params, errorMessage), errorMessage.text().c_str());
	}

	// Windows' own temporary names need 14 characters to spare, and the SEMPQ's path doesn't
	void aSEMPQCanBeMadeInAFolderWithALongPath()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		QString folder = QDir::toNativeSeparators(tempDir->path());
		while (folder.length() < 247)
			folder += "\\" + QString(qMin(100, 247 - folder.length() - 1), 'f');
		QCOMPARE(folder.length(), 247);
		QVERIFY(QDir().mkpath(folder));

		CoreMessage errorMessage;
		const QString output = folder + "\\m.exe";
		QVERIFY2(create(paramsFor(output, mpq), errorMessage), errorMessage.text().c_str());
		QVERIFY(QFile::exists(output));
		QCOMPARE(QDir(folder).entryList(QDir::Files), QStringList({"m.exe"}));
	}

	void aSEMPQInAFolderThatDoesNotExistGivesAnError()
	{
		const QString mpq = writeFile("mod.mpq", mpqContents());
		CoreMessage errorMessage;
		QVERIFY(!create(paramsFor(inTemp("missing/mod.exe"), mpq), errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage.text()).contains("mod.exe"), errorMessage.text().c_str());
		QCOMPARE(filesInTemp(), QStringList({"mod.mpq"}));
	}
};

QTEST_GUILESS_MAIN(SEMPQTests)
#include "tst_sempq.moc"
