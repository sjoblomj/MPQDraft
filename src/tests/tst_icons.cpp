/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_icons.cpp : Tests that a malformed icon file is rejected, rather than making
// MPQDraft read outside it and copy that memory into the SEMPQ.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
// Before Qt, whose qresource.h has the same include guard
#include "common/QResource.h"
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <string>
#include "core/MPQDraftPlugin.h"
#include "sempq/IconFile.h"
#include "sempq/SEMPQCreator.h"
#include "tests/testbinaries.h"

// A valid icon with the given number of images, each 8 bytes long
static QByteArray makeIcon(WORD count)
{
	const DWORD imageSize = 8;
	QByteArray data(sizeof(ICONDIR) + count * sizeof(ICONDIRENTRY) + count * imageSize, '\0');

	ICONDIR* pDir = (ICONDIR*)data.data();
	pDir->idType = 1;
	pDir->idCount = count;

	ICONDIRENTRY* pEntries = (ICONDIRENTRY*)(data.data() + sizeof(ICONDIR));
	for (WORD i = 0; i < count; i++)
	{
		pEntries[i].dwBytesInRes = imageSize;
		pEntries[i].dwImageOffset = sizeof(ICONDIR) + count * sizeof(ICONDIRENTRY) + i * imageSize;
	}

	return data;
}

static ICONDIRENTRY* entry(QByteArray& icon, int index)
{
	return (ICONDIRENTRY*)(icon.data() + sizeof(ICONDIR)) + index;
}

static bool isValid(const QByteArray& icon)
{
	std::string errorMessage;
	return validateIconData((const BYTE*)icon.constData(), (DWORD)icon.size(), errorMessage);
}

class IconTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> tempDir;

	QString writeIcon(const QByteArray& icon) const
	{
		const QString path = QDir::toNativeSeparators(tempDir->path() + "/test.ico");
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a test file");
		file.write(icon);
		return path;
	}

	bool createSempq(const QString& iconPath, std::string& errorMessage) const
	{
		SEMPQCreationParams params;
		params.outputPath = QDir::toNativeSeparators(tempDir->path() + "/mod.exe").toStdString();
		params.sempqName = "Mod";
		params.iconPath = iconPath.toStdString();
		params.target.useRegistry = false;
		params.target.valueIsFullPath = false;
		params.target.programPath = "C:\\Game.exe";
		params.target.shuntCount = 0;
		params.target.flags = 0;

		SEMPQCreator creator(testSEMPQBinaries());
		CoreMessage error;
		const bool bCreated = creator.createSEMPQ(params, nullptr, nullptr, error);
		errorMessage = error.text();
		return bCreated;
	}

private slots:
	// The SEMPQ creator makes its temporary files in the run's folder, as MPQDraft does
	void initTestCase()
	{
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

	// --- The check ----------------------------------------------------------

	void acceptsValidIcons()
	{
		QVERIFY(isValid(makeIcon(1)));
		QVERIFY(isValid(makeIcon(3)));
	}

	void rejectsDataTooSmallForTheHeader()
	{
		QVERIFY(!isValid(QByteArray(sizeof(ICONDIR) - 1, '\0')));
	}

	void rejectsWrongHeaderValues()
	{
		QByteArray reserved = makeIcon(1);
		((ICONDIR*)reserved.data())->idReserved = 1;
		QVERIFY(!isValid(reserved));

		QByteArray cursor = makeIcon(1);
		((ICONDIR*)cursor.data())->idType = 2;
		QVERIFY(!isValid(cursor));

		QByteArray empty = makeIcon(1);
		((ICONDIR*)empty.data())->idCount = 0;
		QVERIFY(!isValid(empty));
	}

	void rejectsMoreEntriesThanFit()
	{
		QByteArray icon = makeIcon(1);
		((ICONDIR*)icon.data())->idCount = 65535;
		QVERIFY(!isValid(icon));
	}

	void rejectsImageStartingAfterTheEnd()
	{
		QByteArray icon = makeIcon(1);
		entry(icon, 0)->dwImageOffset = (DWORD)icon.size() + 1;
		QVERIFY(!isValid(icon));
	}

	void rejectsImageEndingAfterTheEnd()
	{
		QByteArray icon = makeIcon(2);
		entry(icon, 1)->dwBytesInRes += 1;
		QVERIFY(!isValid(icon));
	}

	// Adding these up naively wraps around to a small number
	void rejectsOffsetAndSizeThatOverflow()
	{
		QByteArray icon = makeIcon(1);
		entry(icon, 0)->dwImageOffset = 0xFFFFFFF0;
		entry(icon, 0)->dwBytesInRes = 0x20;
		QVERIFY(!isValid(icon));
	}

	void rejectsEmptyImages()
	{
		QByteArray icon = makeIcon(1);
		entry(icon, 0)->dwBytesInRes = 0;
		QVERIFY(!isValid(icon));
	}

	void errorSaysWhatIsWrong()
	{
		std::string errorMessage;
		const QByteArray icon(2, '\0');
		QVERIFY(!validateIconData((const BYTE*)icon.constData(), (DWORD)icon.size(), errorMessage));
		QVERIFY(!errorMessage.empty());
	}

	// --- Files --------------------------------------------------------------

	void fileCheckAcceptsAValidFile()
	{
		std::string errorMessage;
		QVERIFY2(validateIconFile(writeIcon(makeIcon(2)).toStdString(), errorMessage), errorMessage.c_str());
	}

	void fileCheckRejectsAnInvalidFile()
	{
		QByteArray icon = makeIcon(1);
		entry(icon, 0)->dwImageOffset = 0x7FFFFFFF;

		std::string errorMessage;
		QVERIFY(!validateIconFile(writeIcon(icon).toStdString(), errorMessage));
		QVERIFY(QString::fromStdString(errorMessage).contains("test.ico"));
	}

	void fileCheckRejectsAMissingFile()
	{
		std::string errorMessage;
		QVERIFY(!validateIconFile(QDir::toNativeSeparators(tempDir->path() + "/missing.ico").toStdString(), errorMessage));
		QVERIFY(QString::fromStdString(errorMessage).contains("missing.ico"));
	}

	// The wizard checks the icon as its path is typed, so a file of gigabytes
	// mustn't be read whole
	void fileCheckRejectsAFileTooLargeForAnIcon()
	{
		const QString path = QDir::toNativeSeparators(tempDir->path() + "/large.ico");
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(makeIcon(1));
		file.close();
		QVERIFY(file.resize(MAX_ICON_FILE_SIZE + 1));

		std::string errorMessage;
		QVERIFY(!validateIconFile(path.toLocal8Bit().toStdString(), errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage).contains("too large"), errorMessage.c_str());
	}

	// The path is in the system code page, and the message in UTF-8, as the GUI and
	// the command line show it
	void theFileCheckGivesThePathInUTF8()
	{
		const QString name = QString::fromUtf8("bl\xC3\xA5.ico");
		const QString path = QDir::toNativeSeparators(tempDir->path() + "/" + name);
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(QByteArray(2, '\0'));
		file.close();

		std::string errorMessage;
		QVERIFY(!validateIconFile(path.toLocal8Bit().toStdString(), errorMessage));
		QVERIFY2(QString::fromUtf8(errorMessage.c_str()).contains(name), errorMessage.c_str());
	}

	// --- SEMPQ creation -----------------------------------------------------

	void sempqCreatorRejectsABadIconBeforeWritingAnything()
	{
		QByteArray icon = makeIcon(1);
		entry(icon, 0)->dwImageOffset = 0x7FFFFFFF;

		std::string errorMessage;
		QVERIFY(!createSempq(writeIcon(icon), errorMessage));
		QVERIFY2(QString::fromStdString(errorMessage).contains("test.ico"), errorMessage.c_str());
		QVERIFY(!QFile::exists(tempDir->path() + "/mod.exe"));
	}

	void sempqCreatorAcceptsAValidIcon()
	{
		std::string errorMessage;
		QVERIFY2(createSempq(writeIcon(makeIcon(1)), errorMessage), errorMessage.c_str());
		QVERIFY(QFile::exists(tempDir->path() + "/mod.exe"));
	}
};

QTEST_GUILESS_MAIN(IconTests)
#include "tst_icons.moc"
