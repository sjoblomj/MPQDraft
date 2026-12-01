/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_icons.cpp : Tests that a malformed icon file is rejected, rather than making
// MPQDraft read outside it and copy that memory into the SEMPQ.

#ifdef _WIN32
#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
// Before Qt, whose qresource.h has the same include guard
#include "common/QResource.h"
#endif
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <string>
#include "core/MPQDraftPlugin.h"
#include "sempq/IconFile.h"
#include "sempq/SEMPQCreator.h"
#ifdef _WIN32
#include "tests/testbinaries.h"
#endif

// A valid icon with the given number of images, each 8 bytes long
static QByteArray makeIcon(uint16_t count)
{
	const uint32_t imageSize = 8;
	QByteArray data(sizeof(ICONDIR) + count * sizeof(ICONDIRENTRY) + count * imageSize, '\0');

	ICONDIR* pDir = (ICONDIR*)data.data();
	pDir->idType = 1;
	pDir->idCount = count;

	ICONDIRENTRY* pEntries = (ICONDIRENTRY*)(data.data() + sizeof(ICONDIR));
	for (uint16_t i = 0; i < count; i++)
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
	return validateIconData((const uint8_t*)icon.constData(), (uint32_t)icon.size(), errorMessage);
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

	SEMPQCreationParams paramsWithIcon(const QString& iconPath) const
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
		return params;
	}

#ifdef _WIN32
	bool createSempq(const QString& iconPath, std::string& errorMessage) const
	{
		const SEMPQCreationParams params = paramsWithIcon(iconPath);
		SEMPQCreator creator(testSEMPQBinaries());
		CoreMessage error;
		const bool bCreated = creator.createSEMPQ(params, nullptr, nullptr, error);
		errorMessage = error.text();
		return bCreated;
	}
#endif

private slots:
	// The SEMPQ creator makes its temporary files in the run's folder, as MPQDraft does
	void initTestCase()
	{
#ifdef _WIN32
		QResourceInitialize();
#endif
	}

	void cleanupTestCase()
	{
#ifdef _WIN32
		DeleteTemporaryFiles();
		QResourceDestroy();
#endif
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
		QVERIFY(!validateIconData((const uint8_t*)icon.constData(), (uint32_t)icon.size(), errorMessage));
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

	// What's read is what was checked, so a file that changes after can't get past the check
	void readingAFileGivesTheDataThatWasChecked()
	{
		const QByteArray icon = makeIcon(2);
		std::vector<uint8_t> data;
		CoreMessage error;
		QVERIFY2(readIconFile(writeIcon(icon).toStdString(), data, error), error.text().c_str());
		QCOMPARE(QByteArray((const char*)data.data(), (int)data.size()), icon);
	}

	void readingAFileSaysWhatIsWrongWithIt()
	{
		QByteArray icon = makeIcon(1);
		entry(icon, 0)->dwImageOffset = 0x7FFFFFFF;
		std::vector<uint8_t> data;
		CoreMessage error;
		QVERIFY(!readIconFile(writeIcon(icon).toStdString(), data, error));
		QCOMPARE(error.code, CoreMessageCode::InvalidIcon);
		QVERIFY(data.empty());

		QVERIFY(!readIconFile(QDir::toNativeSeparators(tempDir->path() + "/missing.ico").toStdString(), data, error));
		QCOMPARE(error.code, CoreMessageCode::IconMissing);
	}

	// checkSEMPQParams gives the icon as it checked it, for createSEMPQ to write
	void theParametersCheckGivesTheIconItChecked()
	{
		const QByteArray icon = makeIcon(1);
		const SEMPQCreationParams params = paramsWithIcon(writeIcon(icon));
		std::vector<uint8_t> data;
		CoreMessage error;
		QVERIFY2(checkSEMPQParams(params, error, &data), error.text().c_str());
		QCOMPARE(QByteArray((const char*)data.data(), (int)data.size()), icon);
	}

	// --- The icon's group, as a program's resources have it -----------------

	// A header, and an entry of 14 bytes for each image, which is numbered from 1
	void theGroupListsEachImageByItsNumber()
	{
		QByteArray icon = makeIcon(3);
		for (int i = 0; i < 3; i++)
		{
			entry(icon, i)->bWidth = (uint8_t)(16 << i);
			entry(icon, i)->bHeight = (uint8_t)(16 << i);
			entry(icon, i)->bColorCount = (uint8_t)i;
			entry(icon, i)->wPlanes = 1;
			entry(icon, i)->wBitCount = 32;
		}

		const std::vector<uint8_t> group = iconGroupFor((const uint8_t*)icon.constData());
		QCOMPARE((int)group.size(), 6 + 3 * 14);
		QCOMPARE(QByteArray((const char*)group.data(), 6), QByteArray("\0\0\1\0\3\0", 6));
		for (int i = 0; i < 3; i++)
		{
			const uint8_t* lpEntry = group.data() + 6 + i * 14;
			QCOMPARE((int)lpEntry[0], 16 << i);
			QCOMPARE((int)lpEntry[1], 16 << i);
			QCOMPARE((int)lpEntry[2], i);
			QCOMPARE((int)lpEntry[3], 0);
			QCOMPARE(lpEntry[4] | lpEntry[5] << 8, 1);
			QCOMPARE(lpEntry[6] | lpEntry[7] << 8, 32);
			QCOMPARE((uint32_t)(lpEntry[8] | lpEntry[9] << 8 | lpEntry[10] << 16 | (uint32_t)lpEntry[11] << 24), (uint32_t)8);
			QCOMPARE(lpEntry[12] | lpEntry[13] << 8, i + 1);
		}
	}

	// --- SEMPQ creation -----------------------------------------------------

#ifdef _WIN32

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
#endif
};

QTEST_GUILESS_MAIN(IconTests)
#include "tst_icons.moc"
