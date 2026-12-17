/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_peresources.cpp : Tests reading resources from Windows programs' and
// DLLs' files (core/PEResources.h), on any system, from DLLs the tests make
// (testpe.h). Each is also read through System.h, which on Windows is
// Windows' own reading, so the two are checked against each other there; on
// Windows, so are MPQDraft's own programs and the test plugins.

#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <string>
#include "core/PEResources.h"
#include "core/PluginDescription.h"
#include "core/PluginManager.h"
#include "core/System.h"
#include "sempq/SEMPQCreator.h"
#include "sempq/SEMPQData.h"
#include "tests/testpe.h"

static const unsigned int RCDATA = 10;
static const char *const DESCRIPTION = "id=org.mpqdraft.generated\nname=Generated plugin\n";

class PEResourceTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;

	std::string write(const QString &name, const QByteArray &contents) const
	{
		QFile file(tempDir->path() + "/" + name);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test file");
		file.write(contents);
		return QDir::toNativeSeparators(tempDir->path() + "/" + name).toStdString();
	}

	// A plugin's file with only its description
	std::string writePlugin(const QString &name) const
	{
		return write(name, makeTestPE({{RCDATA, PLUGIN_DESCRIPTION_RESOURCE, DESCRIPTION}}));
	}

	// Reads it both ways, which have to agree, and gives what was read
	static bool readBothWays(const std::string &path, const char *type, const char *name, bool &found, std::string &data)
	{
		bool foundBySystem = false;
		std::string bySystem;
		const PEResourceId typeId(type);
		const bool read = readPEResource(path, typeId, name, 1024 * 1024, found, data);
		if (!typeId.name.empty())
			return read;  // System.h only takes numbered types
		unsigned long error = 0;
		const bool readBySystem = readLibraryResource(path, name, typeId.number, 1024 * 1024, foundBySystem, bySystem, error);
		if (read != readBySystem || found != foundBySystem || data != bySystem)
			qWarning("Read %d, found %d, %d bytes; the system read %d, found %d, %d bytes", read, found, (int)data.size(),
				readBySystem, foundBySystem, (int)bySystem.size());
		return read == readBySystem && found == foundBySystem && data == bySystem && read;
	}

	static bool readImage(const std::string &path, std::string &data)
	{
		data = "left over";
		return ReadPluginImage(path, data);
	}

private slots:
	void init()
	{
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
	}

	// --- Finding resources ----------------------------------------------------

	void aNamedResourceOfANumberedTypeIsRead()
	{
		bool found = false;
		std::string data;
		QVERIFY(readBothWays(writePlugin("plugin.qdp"), "#10", PLUGIN_DESCRIPTION_RESOURCE, found, data));
		QVERIFY(found);
		QCOMPARE(data, std::string(DESCRIPTION));
	}

	void namesAreFoundWhateverTheirCase()
	{
		bool found = false;
		std::string data;
		QVERIFY(readBothWays(writePlugin("plugin.qdp"), "#10", "mpqdraft_plugin", found, data));
		QVERIFY(found);
	}

	void aResourceOfANamedTypeIsRead()
	{
		const std::string path = write("named.exe", makeTestPE({{"BIN", "STUBDATA", "stub data"}, {RCDATA, 7, "other"}}));
		bool found = false;
		std::string data;
		QVERIFY(readPEResource(path, "BIN", "STUBDATA", 100, found, data));
		QVERIFY(found);
		QCOMPARE(data, std::string("stub data"));
		QVERIFY(readPEResource(path, RCDATA, 7, 100, found, data));
		QCOMPARE(data, std::string("other"));
	}

	void eachOfSeveralIsReadByItsName()
	{
		const std::string path = write("several.dll", makeTestPE({{RCDATA, "B", "second"}, {RCDATA, "A", "first"},
			{RCDATA, 3, "third"}, {RCDATA, 1, "fourth"}}));
		bool found = false;
		std::string data;
		QVERIFY(readBothWays(path, "#10", "A", found, data));
		QCOMPARE(data, std::string("first"));
		QVERIFY(readBothWays(path, "#10", "B", found, data));
		QCOMPARE(data, std::string("second"));
		QVERIFY(readBothWays(path, "#10", "#3", found, data));
		QCOMPARE(data, std::string("third"));
		QVERIFY(readBothWays(path, "#10", "#1", found, data));
		QCOMPARE(data, std::string("fourth"));
	}

	// Windows prefers the user's language, which isn't known elsewhere, so this
	// isn't compared with Windows. MPQDraft's resources have only one language.
	void ofSeveralLanguagesTheNeutralOneIsTaken()
	{
		bool found = false;
		std::string data;
		QVERIFY(readPEResource(write("neutral.dll", makeTestPE({{RCDATA, "TEXT", "swedish", 0x41D}, {RCDATA, "TEXT", "neutral", 0}})),
			RCDATA, "TEXT", 100, found, data));
		QCOMPARE(data, std::string("neutral"));
		QVERIFY(readPEResource(write("first.dll", makeTestPE({{RCDATA, "TEXT", "swedish", 0x41D}, {RCDATA, "TEXT", "english", 0x409}})),
			RCDATA, "TEXT", 100, found, data));
		QCOMPARE(data, std::string("english"));
	}

	void ofOneLanguageItsTaken()
	{
		bool found = false;
		std::string data;
		QVERIFY(readBothWays(write("swedish.dll", makeTestPE({{RCDATA, "TEXT", "swedish", 0x41D}})), "#10", "TEXT", found, data));
		QCOMPARE(data, std::string("swedish"));
	}

	void aResourceThatIsNotThereIsNotFound()
	{
		const std::string path = writePlugin("plugin.qdp");
		bool found = true;
		std::string data;
		QVERIFY(readBothWays(path, "#10", "NOT_THERE", found, data));
		QVERIFY(!found);
		QVERIFY(readBothWays(path, "#6", PLUGIN_DESCRIPTION_RESOURCE, found, data));
		QVERIFY(!found);
	}

	void aDllWithoutResourcesHasNone()
	{
		bool found = true;
		std::string data;
		QVERIFY(readBothWays(write("empty.dll", makeTestPE({})), "#10", PLUGIN_DESCRIPTION_RESOURCE, found, data));
		QVERIFY(!found);
	}

	void aResourceLargerThanAskedForIsRefused()
	{
		bool found = true;
		std::string data;
		QVERIFY(!readPEResource(writePlugin("plugin.qdp"), RCDATA, PLUGIN_DESCRIPTION_RESOURCE, 10, found, data));
		QVERIFY(!found);
		QVERIFY(data.empty());
	}

	void theResourceIsFoundWhereItIsInTheFile()
	{
		const QByteArray pe = makeTestPE({{RCDATA, PLUGIN_DESCRIPTION_RESOURCE, DESCRIPTION}});
		bool found = false;
		PEResourceLocation location;
		QVERIFY(findPEResource(write("plugin.qdp", pe), RCDATA, PLUGIN_DESCRIPTION_RESOURCE, found, location));
		QVERIFY(found);
		QCOMPARE(pe.mid(location.fileOffset, location.size), QByteArray(DESCRIPTION));
	}

	// --- Files that aren't programs -----------------------------------------

	void aFileThatIsNotAProgramCantBeRead()
	{
		bool found = true;
		std::string data;
		QVERIFY(!readPEResource(write("text.dll", "MZ but not a program"), RCDATA, PLUGIN_DESCRIPTION_RESOURCE, 100, found, data));
		QVERIFY(!found);
		QVERIFY(!readPEResource(write("nothing.dll", ""), RCDATA, PLUGIN_DESCRIPTION_RESOURCE, 100, found, data));
		QVERIFY(!readPEResource(tempDir->path().toStdString() + "/missing.dll", RCDATA, PLUGIN_DESCRIPTION_RESOURCE, 100, found, data));
	}

	void aCutOffProgramCantBeRead()
	{
		const QByteArray pe = makeTestPE({{RCDATA, PLUGIN_DESCRIPTION_RESOURCE, DESCRIPTION}});
		bool found = true;
		std::string data;
		QVERIFY(!readPEResource(write("cut.dll", pe.left(0x210)), RCDATA, PLUGIN_DESCRIPTION_RESOURCE, 1024, found, data));
		QVERIFY(!found);
		QVERIFY(!readPEResource(write("headers.dll", pe.left(0x100)), RCDATA, PLUGIN_DESCRIPTION_RESOURCE, 1024, found, data));
	}

	// Cut off where the resources' data is, though their directory is whole and
	// says the file has them. Windows doesn't run a program whose sections go
	// past the end of its file, so it isn't a program, and in particular not a
	// SEMPQ. LoadLibraryEx still loads it as data on Windows, though not in Wine,
	// so MPQDraft has to check. Found by fuzzing.
	void aProgramCutOffInItsResourcesCantBeRead()
	{
		QByteArray pe = makeTestPE({{"BIN", "STUBDATA", QByteArray(STUBDATASIZE, 'x')}, {RCDATA, PLUGIN_DESCRIPTION_RESOURCE, DESCRIPTION}});
		const int data = (int)std::min(pe.indexOf(QByteArray(STUBDATASIZE, 'x')), pe.indexOf(DESCRIPTION));
		QVERIFY(data > 0x200);
		TestPE::put32(pe, 0x44 + 20 + 96 + 8 * 2 + 4, data - 0x200);	// The resource directory's size
		const std::string path = write("cut.exe", pe.left(data));

		QVERIFY(isWholeProgram(write("whole.exe", pe)));
		QVERIFY(!isWholeProgram(path));
		bool found = true;
		PEResourceLocation location;
		QVERIFY(!findPEResource(path, "BIN", "STUBDATA", found, location));
		QVERIFY(!found);
		QVERIFY(!isSEMPQFile(path));
		std::string text;
		unsigned long error = 0;
		QVERIFY(!readPEResource(path, RCDATA, PLUGIN_DESCRIPTION_RESOURCE, 1024, found, text));
		QVERIFY(!readLibraryResource(path, PLUGIN_DESCRIPTION_RESOURCE, RCDATA, 1024, found, text, error));
		QVERIFY(!found);
		QVERIFY(error != 0);
	}

	// --- What's read from resources -----------------------------------------

	void aProgramsVersionIsReadFromItsVersionInformation()
	{
		const std::string path = write("Game.exe", makeTestPE({{16, 1, makeTestVersionInfo(1, 16, 1, 1)}}));
		QCOMPARE(readPEVersion(path), std::string("1.16.1.1"));
		QCOMPARE(getProgramVersion(path), std::string("1.16.1.1"));
	}

	void aProgramWithoutVersionInformationHasNoVersion()
	{
		const std::string path = writePlugin("plugin.qdp");
		QCOMPARE(readPEVersion(path), std::string());
		QCOMPARE(getProgramVersion(path), std::string());
	}

	void aSEMPQIsToldByItsStubData()
	{
		QVERIFY(isSEMPQFile(write("mod.exe", makeTestPE({{"BIN", "STUBDATA", QByteArray(STUBDATASIZE, 'x')}}))));
		QVERIFY(!isSEMPQFile(write("small.exe", makeTestPE({{"BIN", "STUBDATA", QByteArray(STUBDATASIZE - 1, 'x')}}))));
		QVERIFY(!isSEMPQFile(writePlugin("plugin.exe")));
	}

	// A new-style plugin is listed from its description alone, without running
	// any of it, so on any system
	void aNewStylePluginIsListedFromItsDescription()
	{
		const std::string path = writePlugin("plugin.qdp");
		PluginManager manager;
		CoreMessage error;
		QVERIFY2(manager.addPlugin(path, error), error.text().c_str());
		const PluginInfo *info = manager.getPluginInfo(path);
		QVERIFY(info);
		QCOMPARE(info->strPluginName, std::string("Generated plugin"));
		QCOMPARE(info->description.id, std::string("org.mpqdraft.generated"));
	}

	// --- MPQDraft's own files, on Windows -------------------------------------

	void mpqDraftsOwnFilesAreReadAsWindowsReadsThem()
	{
		const QString folder = QCoreApplication::applicationDirPath();
		const QStringList files = {"TestPlugin2.dll", "TestPluginC.dll", "SamplePlugin.dll", "TestPlugin.dll",
			"MPQStub.exe", "MPQDraftDLL.dll", "kernel/full/DummyGame.exe"};
		int nChecked = 0;
		for (const QString &file : files)
		{
			const std::string path = QDir::toNativeSeparators(folder + "/" + file).toStdString();
			if (!QFile::exists(QString::fromStdString(path)))
				continue;
			bool found = false;
			std::string data;
			QVERIFY2(readBothWays(path, "#10", PLUGIN_DESCRIPTION_RESOURCE, found, data), path.c_str());
			QCOMPARE(readPEVersion(path), getProgramVersion(path));
			nChecked++;
		}
		if (nChecked == 0)
			QSKIP("MPQDraft's own programs and the test plugins are only built for Windows");
		QCOMPARE(readPEVersion(QDir::toNativeSeparators(folder + "/kernel/full/DummyGame.exe").toStdString()), std::string("1.16.1.1"));

		bool found = false;
		std::string data;
		QVERIFY(readPEResource(QDir::toNativeSeparators(folder + "/MPQStub.exe").toStdString(), "BIN", "STUBDATA", 1024 * 1024, found, data));
		QVERIFY(found);
		QVERIFY(data.size() >= STUBDATASIZE);
	}

	// The image is read as the description is
	void aPluginsImageIsRead()
	{
		std::string data;
		QVERIFY(!readImage(writePlugin("without.qdp"), data));
		QVERIFY(data.empty());
		QVERIFY(!readImage(tempDir->path().toStdString() + "/missing.qdp", data));

		const QByteArray image("\x89PNG\0data", 9);
		QVERIFY(readImage(write("with.qdp", makeTestPE({{RCDATA, PLUGIN_DESCRIPTION_RESOURCE, DESCRIPTION}, {RCDATA, PLUGIN_IMAGE_RESOURCE, image}})), data));
		QCOMPARE(QByteArray::fromStdString(data), image);
	}

	// It's there, so its author is told, but it isn't read
	void anImageThatsTooLargeIsFoundWithoutItsData()
	{
		std::string data;
		QVERIFY(readImage(write("large.qdp", makeTestPE({{RCDATA, PLUGIN_IMAGE_RESOURCE, QByteArray(PLUGIN_IMAGE_MAX_SIZE + 1, 'x')}})), data));
		QVERIFY(data.empty());
	}
};

QTEST_GUILESS_MAIN(PEResourceTests)
#include "tst_peresources.moc"
