/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// SEMPQData.cpp - A SEMPQ's settings, packed and unpacked (see SEMPQData.h)

#include "sempq/SEMPQData.h"

#include <cstring>

// The strings, in the order their fields have
static std::string StubSettings::* const stringFields[] = {&StubSettings::registryKey, &StubSettings::registryValue,
	&StubSettings::targetFolder, &StubSettings::targetFileName, &StubSettings::spawnFileName, &StubSettings::parameters};
// Where each of them is, from the target's part
static const size_t stringFieldOffsets[] = {4, 8, 16, 20, 24, 32};
static const size_t stringCount = sizeof(stringFieldOffsets) / sizeof(stringFieldOffsets[0]);

static_assert(sizeof(stringFields) / sizeof(stringFields[0]) == stringCount, "Each string has its field");

static void putDword(unsigned char* lpDest, uint32_t value)
{
	for (int i = 0; i < 4; i++)
		lpDest[i] = (unsigned char)(value >> (8 * i));
}

static uint32_t dwordAt(const unsigned char* lpSource)
{
	return (uint32_t)lpSource[0] | (uint32_t)lpSource[1] << 8 | (uint32_t)lpSource[2] << 16 | (uint32_t)lpSource[3] << 24;
}

size_t stubTextSize(const StubSettings& settings)
{
	size_t size = 0;
	for (const auto field : stringFields)
	{
		if (!(settings.*field).empty())
			size += (settings.*field).size() + 1;
	}
	// Empty strings are the end of the last one, so there's one to be the end of
	return size ? size : 1;
}

bool packStubData(const StubSettings& settings, std::vector<unsigned char>& data)
{
	const size_t size = STUB_HEADER_SIZE + stubTextSize(settings);
	if (size > STUBDATASIZE || settings.name.size() >= STUB_NAME_SIZE || settings.name.find('\0') != std::string::npos)
		return false;

	data.assign(size, 0);
	unsigned char* lpData = data.data();
	unsigned char* lpTarget = lpData + STUB_TARGET_OFFSET;

	putDword(lpData, settings.stamp);
	putDword(lpData + 4, (uint32_t)size);
	memcpy(lpData + 8, settings.name.data(), settings.name.size());
	putDword(lpData + 40, settings.hasMPQ ? 1 : 0);

	putDword(lpTarget, settings.useRegistry ? 1 : 0);
	putDword(lpTarget + 12, settings.valueIsFileName ? 1 : 0);
	putDword(lpTarget + 28, settings.shuntCount);
	putDword(lpTarget + 40, settings.flags);

	// The data was cleared, so each string's end is there already
	const size_t lastEnd = size - 1 - STUB_TARGET_OFFSET;
	size_t nextString = STUB_HEADER_SIZE - STUB_TARGET_OFFSET;
	for (size_t i = 0; i < stringCount; i++)
	{
		const std::string& text = settings.*stringFields[i];
		if (text.empty())
		{
			putDword(lpTarget + stringFieldOffsets[i], (uint32_t)lastEnd);
			continue;
		}
		putDword(lpTarget + stringFieldOffsets[i], (uint32_t)nextString);
		memcpy(lpTarget + nextString, text.data(), text.size());
		nextString += text.size() + 1;
	}

	return true;
}

bool unpackStubData(const void* lpvData, size_t size, StubSettings& settings)
{
	const unsigned char* lpData = (const unsigned char*)lpvData;
	if (!lpData || size < STUB_HEADER_SIZE)
		return false;

	// Only what was written is read, which has to be there
	const size_t written = dwordAt(lpData + 4);
	if (written < STUB_HEADER_SIZE || written > size)
		return false;

	const char* lpszName = (const char*)lpData + 8;
	if (!memchr(lpszName, '\0', STUB_NAME_SIZE))
		return false;

	StubSettings unpacked;
	unpacked.stamp = dwordAt(lpData);
	unpacked.name = lpszName;
	unpacked.hasMPQ = dwordAt(lpData + 40) != 0;

	// Each string is after the fields, inside what was written, and ends there
	const unsigned char* lpTarget = lpData + STUB_TARGET_OFFSET;
	const size_t room = written - STUB_TARGET_OFFSET;
	for (size_t i = 0; i < stringCount; i++)
	{
		const size_t offset = dwordAt(lpTarget + stringFieldOffsets[i]);
		if (offset < STUB_HEADER_SIZE - STUB_TARGET_OFFSET || offset >= room)
			return false;
		const char* lpszText = (const char*)lpTarget + offset;
		if (!memchr(lpszText, '\0', room - offset))
			return false;
		unpacked.*stringFields[i] = lpszText;
	}
	// Strings that share their text can come to more than packStubData writes
	if (stubTextSize(unpacked) > SEMPQ_STRINGS_ROOM)
		return false;

	unpacked.useRegistry = dwordAt(lpTarget) != 0;
	unpacked.valueIsFileName = dwordAt(lpTarget + 12) != 0;
	unpacked.shuntCount = dwordAt(lpTarget + 28);
	unpacked.flags = dwordAt(lpTarget + 40);

	settings = unpacked;
	return true;
}
