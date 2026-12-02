/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// fuzz_stubdata.cpp : The settings a SEMPQ's stub reads from itself

#include "fuzz.h"

#include "sempq/SEMPQData.h"

#include <vector>

static bool sameSettings(const StubSettings &a, const StubSettings &b)
{
	return a.stamp == b.stamp && a.name == b.name && a.hasMPQ == b.hasMPQ && a.useRegistry == b.useRegistry
		&& a.registryKey == b.registryKey && a.registryValue == b.registryValue && a.valueIsFileName == b.valueIsFileName
		&& a.targetFolder == b.targetFolder && a.targetFileName == b.targetFileName && a.spawnFileName == b.spawnFileName
		&& a.parameters == b.parameters && a.shuntCount == b.shuntCount && a.flags == b.flags;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	// A copy of its own size, so reading past it is seen
	const std::vector<uint8_t> stub(data, data + size);
	StubSettings settings;
	if (!unpackStubData(stub.empty() ? NULL : stub.data(), stub.size(), settings))
		return 0;
	FUZZ_CHECK(settings.name.size() < STUB_NAME_SIZE);

	// What was read is read the same once written again
	std::vector<unsigned char> packed;
	FUZZ_CHECK(packStubData(settings, packed));
	StubSettings again;
	FUZZ_CHECK(unpackStubData(packed.data(), packed.size(), again));
	FUZZ_CHECK(sameSettings(settings, again));
	return 0;
}
