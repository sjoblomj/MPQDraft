/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_binaries.cpp : Checks the built SEMPQ stub, patcher DLL and MPQDraft for things that
// make antivirus software more likely to flag them. The stub is the start of
// every SEMPQ, so what holds for it holds for every SEMPQ users make.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <QFile>
#include <QVector>

class BinaryTests : public QObject
{
	Q_OBJECT

private:
	static QString besideTests(const QString& name)
	{
		return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/" + name);
	}

	// Reads a value from the file's version information, or "(missing)"
	static QString versionString(const QString& path, const QString& key)
	{
		const std::wstring widePath = path.toStdWString();
		DWORD dwHandle = 0;
		const DWORD nSize = GetFileVersionInfoSizeW(widePath.c_str(), &dwHandle);
		if (!nSize)
			return "(missing)";

		QVector<BYTE> buffer(nSize);
		if (!GetFileVersionInfoW(widePath.c_str(), 0, nSize, buffer.data()))
			return "(missing)";

		const std::wstring subBlock = (QString("\\StringFileInfo\\040904b0\\") + key).toStdWString();
		LPVOID lpValue = NULL;
		UINT nLength = 0;
		if (!VerQueryValueW(buffer.data(), subBlock.c_str(), &lpValue, &nLength) || !nLength)
			return "(missing)";

		return QString::fromWCharArray((const wchar_t*)lpValue);
	}

	// The names of the file's sections, such as ".text"
	static QStringList sectionNames(const QString& path)
	{
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly))
			return {};
		const QByteArray data = file.readAll();

		const IMAGE_DOS_HEADER* pDos = (const IMAGE_DOS_HEADER*)data.constData();
		const IMAGE_NT_HEADERS* pHeaders = (const IMAGE_NT_HEADERS*)(data.constData() + pDos->e_lfanew);
		const IMAGE_SECTION_HEADER* pSection = IMAGE_FIRST_SECTION(pHeaders);

		QStringList names;
		for (WORD i = 0; i < pHeaders->FileHeader.NumberOfSections; i++, pSection++)
		{
			// Long names, such as those of debug sections, are given as "/<offset>" into a string table
			const QByteArray name((const char*)pSection->Name, strnlen((const char*)pSection->Name, IMAGE_SIZEOF_SHORT_NAME));
			if (name.startsWith('/') && pHeaders->FileHeader.PointerToSymbolTable)
			{
				const int nStrings = pHeaders->FileHeader.PointerToSymbolTable + pHeaders->FileHeader.NumberOfSymbols * 18;
				names << QString::fromLatin1(data.constData() + nStrings + name.mid(1).toInt());
			}
			else
				names << QString::fromLatin1(name);
		}
		return names;
	}

	// The file's headers, or null if it has none, with its bytes kept in data
	static const IMAGE_NT_HEADERS* headersOf(const QString& path, QByteArray& data)
	{
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly))
			return nullptr;
		data = file.readAll();
		if (data.size() < (int)sizeof(IMAGE_DOS_HEADER))
			return nullptr;
		const IMAGE_DOS_HEADER* pDos = (const IMAGE_DOS_HEADER*)data.constData();
		if (pDos->e_lfanew <= 0 || pDos->e_lfanew + (int)sizeof(IMAGE_NT_HEADERS) > data.size())
			return nullptr;
		return (const IMAGE_NT_HEADERS*)(data.constData() + pDos->e_lfanew);
	}

	// Where in the file an address in the loaded image is, or -1
	static qint64 fileOffsetOf(const IMAGE_NT_HEADERS* pHeaders, DWORD dwRVA)
	{
		const IMAGE_SECTION_HEADER* pSection = IMAGE_FIRST_SECTION(pHeaders);
		for (WORD i = 0; i < pHeaders->FileHeader.NumberOfSections; i++, pSection++)
		{
			if (dwRVA >= pSection->VirtualAddress && dwRVA < pSection->VirtualAddress + pSection->SizeOfRawData)
				return (qint64)pSection->PointerToRawData + (dwRVA - pSection->VirtualAddress);
		}
		return -1;
	}

	// The DLLs the file imports, in lower case
	static QStringList importedDLLs(const QString& path)
	{
		QByteArray data;
		const IMAGE_NT_HEADERS* pHeaders = headersOf(path, data);
		if (!pHeaders)
			return {"(unreadable)"};
		const IMAGE_DATA_DIRECTORY& directory = pHeaders->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
		qint64 offset = fileOffsetOf(pHeaders, directory.VirtualAddress);
		QStringList names;
		for (; offset >= 0 && offset + (qint64)sizeof(IMAGE_IMPORT_DESCRIPTOR) <= data.size(); offset += sizeof(IMAGE_IMPORT_DESCRIPTOR))
		{
			const IMAGE_IMPORT_DESCRIPTOR* pImport = (const IMAGE_IMPORT_DESCRIPTOR*)(data.constData() + offset);
			if (!pImport->Name)
				break;
			const qint64 nameOffset = fileOffsetOf(pHeaders, pImport->Name);
			if (nameOffset < 0 || nameOffset >= data.size())
				return {"(unreadable)"};
			names << QString::fromLatin1(data.constData() + nameOffset).toLower();
		}
		return names;
	}

	// The file's application manifest, or an empty array
	static QByteArray manifest(const QString& path)
	{
		HMODULE hModule = LoadLibraryExW(path.toStdWString().c_str(), NULL, LOAD_LIBRARY_AS_DATAFILE);
		if (!hModule)
			return QByteArray();

		QByteArray result;
		HRSRC hResource = FindResourceW(hModule, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(24));  // RT_MANIFEST
		if (hResource)
		{
			HGLOBAL hData = LoadResource(hModule, hResource);
			if (hData)
				result = QByteArray((const char*)LockResource(hData), (int)SizeofResource(hModule, hResource));
		}
		FreeLibrary(hModule);
		return result;
	}

	static void addPrograms()
	{
		QTest::addColumn<QString>("fileName");

		QTest::newRow("SEMPQ stub") << "MPQStub.exe";
		QTest::newRow("MPQDraft") << "MPQDraft.exe";
	}

	static void addBinaries()
	{
		QTest::addColumn<QString>("fileName");

		QTest::newRow("SEMPQ stub") << "MPQStub.exe";
		QTest::newRow("patcher DLL") << "MPQDraftDLL.dll";
	}

private slots:
	void haveVersionInformation_data() { addBinaries(); }

	// Files without it look like they come from nowhere
	void haveVersionInformation()
	{
		QFETCH(QString, fileName);
		const QString path = besideTests(fileName);
		QVERIFY2(QFile::exists(path), qPrintable(path + " is missing"));

		QCOMPARE(versionString(path, "ProductName"), QString("MPQDraft"));
		QCOMPARE(versionString(path, "OriginalFilename"), fileName);
		QVERIFY(versionString(path, "CompanyName") != "(missing)");
		QVERIFY(versionString(path, "FileDescription") != "(missing)");
		QVERIFY(versionString(path, "FileVersion") != "(missing)");
	}

	void programsHaveAManifest_data() { addPrograms(); }

	// Without one, Windows guesses from the file name whether a program is an
	// installer, and runs SEMPQs named "... Patch.exe" or "... Update.exe" as
	// administrator, along with the game they start
	void programsHaveAManifest()
	{
		QFETCH(QString, fileName);
		const QString path = besideTests(fileName);
		QVERIFY2(QFile::exists(path), qPrintable(path + " is missing"));

		const QByteArray xml = manifest(path);
		QVERIFY2(!xml.isEmpty(), qPrintable(fileName + " has no manifest"));
		QVERIFY(xml.contains("<requestedExecutionLevel level=\"asInvoker\" uiAccess=\"false\""));
	}

	static void addAllBinaries()
	{
		QTest::addColumn<QString>("fileName");

		QTest::newRow("SEMPQ stub") << "MPQStub.exe";
		QTest::newRow("patcher DLL") << "MPQDraftDLL.dll";
		QTest::newRow("MPQDraft") << "MPQDraft.exe";
	}

	void importOnlyWindowsOwnDLLs_data() { addAllBinaries(); }

	// Anything else, such as MinGW's libwinpthread-1.dll, isn't on a player's
	// computer, so the game couldn't load the patcher, nor a SEMPQ start
	void importOnlyWindowsOwnDLLs()
	{
		QFETCH(QString, fileName);
		static const QStringList windowsOwn = {"advapi32.dll", "comctl32.dll", "comdlg32.dll", "crypt32.dll", "dwmapi.dll",
			"gdi32.dll", "imm32.dll", "kernel32.dll", "msvcrt.dll", "netapi32.dll", "ntdll.dll", "ole32.dll", "oleaut32.dll",
			"psapi.dll", "rpcrt4.dll", "shell32.dll", "shlwapi.dll", "user32.dll", "userenv.dll", "uxtheme.dll", "version.dll",
			"winmm.dll", "winspool.drv", "ws2_32.dll", "wtsapi32.dll", "mpr.dll", "setupapi.dll", "dbghelp.dll", "bcrypt.dll"};
		const QStringList imported = importedDLLs(besideTests(fileName));
		QVERIFY(!imported.isEmpty());
		// The universal C runtime, which a MinGW with UCRT links to, is Windows' own too
		for (const QString& dll : imported)
			QVERIFY2(windowsOwn.contains(dll) || dll.startsWith("api-ms-win-") || dll == "ucrtbase.dll", qPrintable(fileName + " imports " + dll));
	}

	void areMadeForASLRAndDEP_data() { addAllBinaries(); }

	// What the toolchain gives today, which nothing else would notice it stop giving
	void areMadeForASLRAndDEP()
	{
		QFETCH(QString, fileName);
		QByteArray data;
		const IMAGE_NT_HEADERS* pHeaders = headersOf(besideTests(fileName), data);
		QVERIFY(pHeaders);
		QVERIFY(pHeaders->OptionalHeader.DllCharacteristics & IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE);
		QVERIFY(pHeaders->OptionalHeader.DllCharacteristics & IMAGE_DLLCHARACTERISTICS_NX_COMPAT);
		QVERIFY(!(pHeaders->FileHeader.Characteristics & IMAGE_FILE_RELOCS_STRIPPED));

		const IMAGE_SECTION_HEADER* pSection = IMAGE_FIRST_SECTION(pHeaders);
		for (WORD i = 0; i < pHeaders->FileHeader.NumberOfSections; i++, pSection++)
		{
			const bool bWritableAndExecutable = (pSection->Characteristics & IMAGE_SCN_MEM_WRITE) && (pSection->Characteristics & IMAGE_SCN_MEM_EXECUTE);
			QVERIFY2(!bWritableAndExecutable, qPrintable(fileName + " has a writable, executable section"));
		}
	}

	void haveNoDebugInformationInReleaseBuilds_data() { addBinaries(); }

	void haveNoDebugInformationInReleaseBuilds()
	{
#ifndef NDEBUG
		QSKIP("Debug builds are meant to have debug information");
#endif
		QFETCH(QString, fileName);
		const QStringList sections = sectionNames(besideTests(fileName));
		QVERIFY(!sections.isEmpty());
		for (const QString& section : sections)
			QVERIFY2(!section.startsWith(".debug"), qPrintable(fileName + " has " + section));
	}

	// Qt's plugins are linked into MPQDraft, and each brings libraries, and
	// their licenses, with it. MPQDraft's own images are .ico, .png and .svg,
	// and Qt reads .png without a plugin.
	void mpqDraftHasOnlyTheQtPluginsItNeeds_data()
	{
		QTest::addColumn<QString>("plugin");
		QTest::addColumn<bool>("bNeeded");

		QTest::newRow("Windows") << "QWindowsIntegrationPlugin" << true;
		QTest::newRow("Windows style") << "QWindowsVistaStylePlugin" << true;
		QTest::newRow("ico") << "QICOPlugin" << true;
		QTest::newRow("svg") << "QSvgPlugin" << true;
		QTest::newRow("svg icons") << "QSvgIconPlugin" << true;
		for (const char* lpszUnneeded : {"QGifPlugin", "QICNSPlugin", "QJp2Plugin", "QJpegPlugin", "QMngPlugin",
			"QTgaPlugin", "QTiffPlugin", "QWbmpPlugin", "QWebpPlugin"})
			QTest::newRow(lpszUnneeded) << lpszUnneeded << false;
	}

	void mpqDraftHasOnlyTheQtPluginsItNeeds()
	{
		QFETCH(QString, plugin);
		QFETCH(bool, bNeeded);

		QFile file(besideTests("MPQDraft.exe"));
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QByteArray program = file.readAll();
		// Built without the GUI, it has no Qt at all
		if (!program.contains("QWindowsIntegrationPlugin"))
			QSKIP("MPQDraft was built without Qt");

		// Each plugin's description carries its class name
		QCOMPARE(program.contains(plugin.toLatin1()), bNeeded);
	}
};

QTEST_GUILESS_MAIN(BinaryTests)
#include "tst_binaries.moc"
