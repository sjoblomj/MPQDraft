/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_stubdata.cpp : A SEMPQ's settings, as MPQDraft packs them into the stub
// and the stub unpacks them (sempq/SEMPQData.h), on any system. The layout is
// the one 32-bit Windows has always had, so it's checked byte by byte.

#include <QtTest>
#include <cstdint>
#include <string>
#include <vector>
#include "core/MPQDraftPlugin.h"
#include "sempq/SEMPQCreator.h"
#include "sempq/SEMPQData.h"

class StubDataTests : public QObject
{
	Q_OBJECT

private:
	static StubSettings byPath()
	{
		StubSettings settings;
		settings.stamp = 0x11223344;
		settings.name = "Mod";
		settings.hasMPQ = true;
		settings.targetFolder = "C:\\Game";
		settings.targetFileName = "Game.exe";
		settings.spawnFileName = "Launcher.exe";
		settings.parameters = "-x";
		settings.shuntCount = 2;
		settings.flags = 0x5;
		return settings;
	}

	static StubSettings byRegistry()
	{
		StubSettings settings;
		settings.name = "Registry mod";
		settings.useRegistry = true;
		settings.registryKey = "Software\\Game";
		settings.registryValue = "InstallPath";
		settings.valueIsFileName = true;
		settings.targetFileName = "Game.exe";
		settings.spawnFileName = "Game.exe";
		return settings;
	}

	static uint32_t dwordAt(const std::vector<unsigned char>& data, size_t offset)
	{
		return (uint32_t)data[offset] | (uint32_t)data[offset + 1] << 8 | (uint32_t)data[offset + 2] << 16 | (uint32_t)data[offset + 3] << 24;
	}

	static void putDword(std::vector<unsigned char>& data, size_t offset, uint32_t value)
	{
		for (int i = 0; i < 4; i++)
			data[offset + i] = (unsigned char)(value >> (8 * i));
	}

	// The string at an offset from the target's part, as the stub finds it
	static std::string stringAt(const std::vector<unsigned char>& data, size_t fieldOffset)
	{
		return std::string((const char*)data.data() + STUB_TARGET_OFFSET + dwordAt(data, fieldOffset));
	}

	static void compare(const StubSettings& actual, const StubSettings& expected)
	{
		QCOMPARE(actual.stamp, expected.stamp);
		QCOMPARE(actual.name, expected.name);
		QCOMPARE(actual.hasMPQ, expected.hasMPQ);
		QCOMPARE(actual.useRegistry, expected.useRegistry);
		QCOMPARE(actual.registryKey, expected.registryKey);
		QCOMPARE(actual.registryValue, expected.registryValue);
		QCOMPARE(actual.valueIsFileName, expected.valueIsFileName);
		QCOMPARE(actual.targetFolder, expected.targetFolder);
		QCOMPARE(actual.targetFileName, expected.targetFileName);
		QCOMPARE(actual.spawnFileName, expected.spawnFileName);
		QCOMPARE(actual.parameters, expected.parameters);
		QCOMPARE(actual.shuntCount, expected.shuntCount);
		QCOMPARE(actual.flags, expected.flags);
	}

private slots:
	// The fields before the strings are 32-bit, as on 32-bit Windows, whatever
	// the system the SEMPQ is made on
	void theRoomForTextIsTheSameOnEverySystem()
	{
		QCOMPARE((size_t)STUB_HEADER_SIZE, (size_t)88);
		QCOMPARE(sempqTextRoom(), (size_t)(0x400 - 88));
	}

	void theSettingsComeBackAsTheyWent_data()
	{
		QTest::addColumn<bool>("registry");
		QTest::newRow("by path") << false;
		QTest::newRow("by registry") << true;
	}

	void theSettingsComeBackAsTheyWent()
	{
		QFETCH(bool, registry);
		const StubSettings settings = registry ? byRegistry() : byPath();
		std::vector<unsigned char> data;
		QVERIFY(packStubData(settings, data));
		QCOMPARE(data.size(), STUB_HEADER_SIZE + stubTextSize(settings));

		StubSettings unpacked;
		QVERIFY(unpackStubData(data.data(), data.size(), unpacked));
		compare(unpacked, settings);
	}

	// Where the stub has always looked for each field
	void theFieldsAreWhereTheStubLooks()
	{
		std::vector<unsigned char> data;
		QVERIFY(packStubData(byPath(), data));

		QCOMPARE(dwordAt(data, 0), (uint32_t)0x11223344);
		QCOMPARE(dwordAt(data, 4), (uint32_t)data.size());
		QCOMPARE(std::string((const char*)data.data() + 8), std::string("Mod"));
		QCOMPARE(dwordAt(data, 40), (uint32_t)1);	// Has an MPQ
		QCOMPARE((size_t)STUB_TARGET_OFFSET, (size_t)44);
		QCOMPARE(dwordAt(data, 44), (uint32_t)0);	// Not by the registry
		QCOMPARE(dwordAt(data, 56), (uint32_t)0);	// The value isn't the program
		QCOMPARE(stringAt(data, 60), std::string("C:\\Game"));
		QCOMPARE(stringAt(data, 64), std::string("Game.exe"));
		QCOMPARE(stringAt(data, 68), std::string("Launcher.exe"));
		QCOMPARE(dwordAt(data, 72), (uint32_t)2);	// The shunt count
		QCOMPARE(stringAt(data, 76), std::string("-x"));
		QCOMPARE(dwordAt(data, 80), (uint32_t)0);	// The icon, which isn't used
		QCOMPARE(dwordAt(data, 84), (uint32_t)5);	// The flags

		// The strings follow, in the order they've always had, each with its terminator
		QCOMPARE(dwordAt(data, 60), (uint32_t)44);
		QCOMPARE(std::string((const char*)data.data() + 88, data.size() - 88),
			std::string("C:\\Game\0Game.exe\0Launcher.exe\0-x\0", 33));

		// A string that's empty takes no room, and is read as empty
		QCOMPARE(stringAt(data, 48), std::string());
		QCOMPARE(stringAt(data, 52), std::string());
	}

	// Nothing is left from memory, so the same settings give the same bytes
	void theSameSettingsGiveTheSameBytes()
	{
		std::vector<unsigned char> first, second;
		QVERIFY(packStubData(byRegistry(), first));
		QVERIFY(packStubData(byRegistry(), second));
		QCOMPARE(first, second);
	}

	void settingsWithNoTextStillHaveAStringToPointAt()
	{
		StubSettings settings;
		settings.name = "Empty";
		std::vector<unsigned char> data;
		QVERIFY(packStubData(settings, data));
		StubSettings unpacked;
		QVERIFY(unpackStubData(data.data(), data.size(), unpacked));
		compare(unpacked, settings);
	}

	void whatDoesntFitIsntPacked()
	{
		StubSettings settings = byPath();
		std::vector<unsigned char> data;

		settings.parameters = std::string(sempqTextRoom() - stubTextSize(byPath()) + 2, 'x');
		QCOMPARE(stubTextSize(settings), sempqTextRoom());
		QVERIFY(packStubData(settings, data));
		QCOMPARE(data.size(), (size_t)0x400);

		settings.parameters += "x";
		QVERIFY(!packStubData(settings, data));

		settings = byPath();
		settings.name = std::string(STUB_NAME_SIZE, 'n');
		QVERIFY(!packStubData(settings, data));
		settings.name.pop_back();
		QVERIFY(packStubData(settings, data));
	}

	// The stub reads its settings from its own file, which may be damaged, and
	// must say so rather than read outside them
	void damagedSettingsAreRefused()
	{
		std::vector<unsigned char> good;
		QVERIFY(packStubData(byPath(), good));
		StubSettings unpacked;

		// Too short, and a size that's more than there is or less than the fields
		QVERIFY(!unpackStubData(good.data(), STUB_HEADER_SIZE - 1, unpacked));
		QVERIFY(!unpackStubData(good.data(), good.size() - 1, unpacked));
		std::vector<unsigned char> data = good;
		putDword(data, 4, STUB_HEADER_SIZE - 1);
		QVERIFY(!unpackStubData(data.data(), data.size(), unpacked));

		// A string that's inside the fields, past the end, or not ended
		for (size_t field : {48, 52, 60, 64, 68, 76})
		{
			for (uint32_t offset : {(uint32_t)0, (uint32_t)43, (uint32_t)(data.size() - STUB_TARGET_OFFSET), (uint32_t)0xFFFFFFF0})
			{
				data = good;
				putDword(data, field, offset);
				QVERIFY2(!unpackStubData(data.data(), data.size(), unpacked), qPrintable(QString("field %1, offset %2").arg(field).arg(offset)));
			}
		}
		data = good;
		data.back() = 'x';
		QVERIFY(!unpackStubData(data.data(), data.size(), unpacked));

		// A name that isn't ended
		data = good;
		std::fill(data.begin() + 8, data.begin() + 8 + STUB_NAME_SIZE, 'n');
		QVERIFY(!unpackStubData(data.data(), data.size(), unpacked));
	}

	// Strings that share their text, so there's more of it than a stub has room
	// for, which packStubData never writes. Found by fuzzing.
	void moreTextThanAStubHoldsIsRefused()
	{
		StubSettings settings;
		settings.parameters = std::string(200, 'x');
		std::vector<unsigned char> data;
		QVERIFY(packStubData(settings, data));
		StubSettings unpacked;
		for (size_t field : {48, 52, 60})
			putDword(data, field, dwordAt(data, 76));
		QVERIFY(unpackStubData(data.data(), data.size(), unpacked));	// Four times 201 bytes fit
		putDword(data, 64, dwordAt(data, 76));
		QVERIFY(!unpackStubData(data.data(), data.size(), unpacked));	// Five don't
	}

	// The stub's resource is larger than what was written over it; only what was is read
	void onlyTheSizeWrittenIsRead()
	{
		std::vector<unsigned char> data;
		QVERIFY(packStubData(byPath(), data));
		data.resize(0x400, 'z');
		StubSettings unpacked;
		QVERIFY(unpackStubData(data.data(), data.size(), unpacked));
		compare(unpacked, byPath());
	}

	// The creator's settings for a SEMPQ, and the room checkSEMPQParams counted for them
	void aSEMPQsSettingsComeFromItsParameters()
	{
		SEMPQCreationParams params;
		params.sempqName = "A name that's longer than the stub has room for";
		params.mpqPath = "mod.mpq";
		params.target.programPath = "C:\\Game\\Launcher.exe";
		params.target.targetFileName = "Game.exe";
		params.target.parameters = "-x";
		params.target.flags = 3;
		params.target.shuntCount = 1;

		StubSettings settings = stubSettingsFor(params, 0x1234);
		QCOMPARE(settings.stamp, (uint32_t)0x1234);
		QCOMPARE(settings.name, cutSEMPQName(params.sempqName));
		QVERIFY(settings.hasMPQ);
		QVERIFY(!settings.useRegistry);
		QCOMPARE(settings.targetFolder, std::string("C:\\Game"));
		QCOMPARE(settings.spawnFileName, std::string("Launcher.exe"));
		QCOMPARE(settings.targetFileName, std::string("Game.exe"));
		QCOMPARE(settings.parameters, std::string("-x"));
		QCOMPARE(settings.flags, (uint32_t)3);
		QCOMPARE(settings.shuntCount, (uint32_t)1);
		QCOMPARE(stubTextSize(settings), sempqTextSize(params.target));

		// The program patched is the one started, unless it's a launcher's
		params.target.targetFileName.clear();
		params.mpqPath.clear();
		settings = stubSettingsFor(params, 0);
		QVERIFY(!settings.hasMPQ);
		QCOMPARE(settings.targetFileName, std::string("Launcher.exe"));
		QCOMPARE(stubTextSize(settings), sempqTextSize(params.target));

		params.target = PatchTarget();
		params.target.useRegistry = true;
		params.target.registryKey = "Software\\Game";
		params.target.registryValue = "InstallPath";
		params.target.valueIsFullPath = true;
		settings = stubSettingsFor(params, 0);
		QVERIFY(settings.useRegistry);
		QVERIFY(settings.valueIsFileName);
		QCOMPARE(settings.registryKey, std::string("Software\\Game"));
		QCOMPARE(settings.registryValue, std::string("InstallPath"));
		QCOMPARE(settings.targetFolder, std::string());
		QCOMPARE(stubTextSize(settings), sempqTextSize(params.target));
	}
};

QTEST_GUILESS_MAIN(StubDataTests)
#include "tst_stubdata.moc"
