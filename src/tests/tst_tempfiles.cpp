/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.
*/

// tst_tempfiles.cpp : Tests where MPQDraft and SEMPQs put the files they
// unpack, and that what an earlier run couldn't delete is deleted later.
// A program the game started may outlive it with the patcher DLL loaded, so
// that the DLL can't be deleted as MPQDraft exits.

#define NOMINMAX
#include <windows.h>
// Before Qt's headers, as Qt's qresource.h uses the same include guard
#include "common/QResource.h"
#include "core/GameReports.h"
#include "core/System.h"
#include <QtTest>
#include <QFile>
#include <QTemporaryDir>

class TempFileTests : public QObject
{
	Q_OBJECT

private:
	std::unique_ptr<QTemporaryDir> tempDir;
	QByteArray savedTMP;
	QByteArray efsData;

	// MPQDraft's folder in the Windows temporary folder, which is the test's own
	QString mpqdraftFolder() const
	{
		return QDir::toNativeSeparators(tempDir->filePath("MPQDraft"));
	}

	static QString thisRunsFolder()
	{
		char szFolder[MAX_PATH + 1] = "";
		if (!GetTemporaryFolder(szFolder))
			return QString();
		return QString::fromLocal8Bit(szFolder);
	}

	// What an earlier run left: its folder, with a file in it and in a folder of
	// a plugin's, and no lock, as a run's lock goes when the run ends
	QString leftoverRun(const QString& name)
	{
		const QString folder = mpqdraftFolder() + "\\" + name;
		if (!QDir().mkpath(folder + "\\1"))
			qFatal("Could not make a test folder");
		writeFile(folder + "\\Res1.tmp", "patcher");
		writeFile(folder + "\\1\\plugin.dll", "plugin");
		return folder;
	}

	static void writeFile(const QString& path, const QByteArray& contents)
	{
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size())
			qFatal("Could not write a test file");
	}

	// Holds a file open as Windows holds a loaded DLL's: it can't be deleted
	static HANDLE holdOpen(const QString& path, DWORD dwCreation = OPEN_EXISTING)
	{
		return CreateFileA(path.toLocal8Bit().constData(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
			NULL, dwCreation, FILE_ATTRIBUTE_NORMAL, NULL);
	}

	// A file with one embedded file, component 1 and file 1, that says "module"
	QByteArray fileWithAnEmbeddedFile()
	{
		QTemporaryDir dir;
		const QByteArray efsPath = QDir::toNativeSeparators(dir.filePath("sempq.bin")).toLocal8Bit();
		writeFile(QString::fromLocal8Bit(efsPath), QByteArray(1000, '\0'));
		const QString modulePath = QDir::toNativeSeparators(dir.filePath("module.txt"));
		writeFile(modulePath, "module");

		EFSHANDLEFORWRITE hEFS = OpenEFSFileForWrite(efsPath.constData(), 0);
		if (!hEFS || !AddToEFSFile(hEFS, modulePath.toLocal8Bit().constData(), 1, 1, 0, 0) || !CloseEFSFileForWrite(hEFS))
			qFatal("Could not make a test file with an embedded file");

		QFile efsFile(QString::fromLocal8Bit(efsPath));
		if (!efsFile.open(QIODevice::ReadOnly))
			qFatal("Could not read a test file");
		return efsFile.readAll();
	}

	QString extractModule()
	{
		EFSHANDLEFORREAD hRead = GetEFSHandleFromMappedFile((const BYTE*)efsData.constData(), (DWORD)efsData.size());
		char szPath[MAX_PATH + 1] = "";
		if (!hRead || !ExtractTempEFSFile(hRead, 1, 1, szPath))
			return QString();
		return QString::fromLocal8Bit(szPath);
	}

	void restoreTMP()
	{
		SetEnvironmentVariableA("TMP", savedTMP.isEmpty() ? NULL : savedTMP.constData());
	}

	static bool exists(const QString& path)
	{
		return GetFileAttributesA(path.toLocal8Bit().constData()) != INVALID_FILE_ATTRIBUTES;
	}

private slots:
	void initTestCase()
	{
		QResourceInitialize();
		savedTMP = qgetenv("TMP");
		efsData = fileWithAnEmbeddedFile();
	}

	void cleanupTestCase()
	{
		DeleteTemporaryFiles();
		QResourceDestroy();
		restoreTMP();
	}

	// Each test has a Windows temporary folder of its own
	void init()
	{
		// The earlier test's folder is gone, and QTemporaryDir goes by TMP too
		restoreTMP();
		tempDir.reset(new QTemporaryDir());
		QVERIFY(tempDir->isValid());
		QVERIFY(SetEnvironmentVariableA("TMP", QDir::toNativeSeparators(tempDir->path()).toLocal8Bit().constData()));
	}

	void cleanup()
	{
		DeleteTemporaryFiles();
	}

	// --- Where files are unpacked ------------------------------------------------

	void eachRunHasAFolderOfItsOwnInMPQDraftsFolder()
	{
		const QString folder = thisRunsFolder();
		QVERIFY(!folder.isEmpty());
		QCOMPARE(QDir::toNativeSeparators(QFileInfo(folder).absolutePath()), mpqdraftFolder());
		QVERIFY(QFileInfo(folder).isDir());
		QCOMPARE(thisRunsFolder(), folder);
	}

	void unpackedFilesGoInTheRunsFolder()
	{
		const QString path = extractModule();
		QVERIFY(!path.isEmpty());
		QCOMPARE(QDir::toNativeSeparators(QFileInfo(path).absolutePath()), thisRunsFolder());

		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		QCOMPARE(file.readAll(), QByteArray("module"));
	}

	// So that one left by a run that was ended is deleted with the rest of it
	void temporaryFilesGoInTheRunsFolder()
	{
		const QString file = QString::fromLocal8Bit(createTemporaryFile("tst").c_str());
		QVERIFY(!file.isEmpty());
		QVERIFY(QFileInfo(file).isFile());
		QCOMPARE(QDir::toNativeSeparators(QFileInfo(file).absolutePath()), thisRunsFolder());

		const QString reportFile = QString::fromLocal8Bit(createGameReportFile().c_str());
		QCOMPARE(QDir::toNativeSeparators(QFileInfo(reportFile).absolutePath()), thisRunsFolder());
	}

	void theRunsFolderIsDeletedWithItsFiles()
	{
		const QString folder = thisRunsFolder();
		QVERIFY(!folder.isEmpty());
		const QString path = extractModule();
		QVERIFY(!path.isEmpty());

		DeleteTemporaryFiles();
		QVERIFY(!exists(path));
		QVERIFY(!exists(folder));
		// Nothing at all is left in the temporary folder
		QVERIFY(!exists(mpqdraftFolder()));
	}

	void aRunAfterDeletingHasANewFolder()
	{
		QVERIFY(!thisRunsFolder().isEmpty());
		DeleteTemporaryFiles();
		const QString second = thisRunsFolder();
		QVERIFY(!second.isEmpty());
		QVERIFY(QFileInfo(second).isDir());
	}

	// --- What earlier runs left ----------------------------------------------------

	void whatAnEndedRunLeftIsDeleted()
	{
		const QString leftover = leftoverRun("Run1A2B");
		DeleteLeftoverTemporaryFiles();
		QVERIFY(!exists(leftover));
	}

	void aRunStillGoingIsLeftAlone()
	{
		// Another MPQDraft, or a SEMPQ, whose game is running
		const QString leftover = leftoverRun("Run3C4D");
		HANDLE hLock = holdOpen(leftover + ".tmp", CREATE_NEW);
		QVERIFY(hLock != INVALID_HANDLE_VALUE);

		DeleteLeftoverTemporaryFiles();
		CloseHandle(hLock);
		QVERIFY(exists(leftover + "\\Res1.tmp"));
		QVERIFY(exists(leftover + "\\1\\plugin.dll"));
	}

	void thisRunsOwnFilesAreLeftAlone()
	{
		const QString path = extractModule();
		QVERIFY(!path.isEmpty());
		DeleteLeftoverTemporaryFiles();
		QVERIFY(exists(path));
	}

	void aFileStillInUseStaysUntilNextTime()
	{
		const QString leftover = leftoverRun("Run5E6F");
		HANDLE hDLL = holdOpen(leftover + "\\Res1.tmp");
		QVERIFY(hDLL != INVALID_HANDLE_VALUE);

		DeleteLeftoverTemporaryFiles();
		QVERIFY(exists(leftover + "\\Res1.tmp"));
		QVERIFY(!exists(leftover + "\\1"));

		CloseHandle(hDLL);
		DeleteLeftoverTemporaryFiles();
		QVERIFY(!exists(leftover));
		QVERIFY(!exists(mpqdraftFolder()));
	}

	void whatThisRunCouldntDeleteIsDeletedNextTime()
	{
		const QString folder = thisRunsFolder();
		QVERIFY(!folder.isEmpty());
		const QString path = extractModule();
		HANDLE hDLL = holdOpen(path);
		QVERIFY(hDLL != INVALID_HANDLE_VALUE);

		DeleteTemporaryFiles();
		QVERIFY(exists(path));
		QVERIFY(path.startsWith(folder + "\\"));

		CloseHandle(hDLL);
		DeleteLeftoverTemporaryFiles();
		QVERIFY(!exists(folder));
	}

	void nothingToDeleteIsFine()
	{
		DeleteLeftoverTemporaryFiles();
		QVERIFY(!exists(mpqdraftFolder()) || QFileInfo(mpqdraftFolder()).isDir());
	}

	void aRunStillGoingKeepsMPQDraftsFolder()
	{
		const QString path = extractModule();
		QVERIFY(!path.isEmpty());
		leftoverRun("Run9C0D");
		DeleteLeftoverTemporaryFiles();
		QVERIFY(exists(path));
	}

	void otherFilesInTheTemporaryFolderAreLeftAlone()
	{
		const QString other = QDir::toNativeSeparators(tempDir->filePath("Res9.tmp"));
		writeFile(other, "someone else's");
		leftoverRun("Run7A8B");
		DeleteLeftoverTemporaryFiles();
		QVERIFY(exists(other));
	}
};

QTEST_GUILESS_MAIN(TempFileTests)
#include "tst_tempfiles.moc"
