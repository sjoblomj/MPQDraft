/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// fuzz_icon.cpp : An icon file for a SEMPQ, and the icon group made from it

#include "fuzz.h"

#include "sempq/IconFile.h"

#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > MAX_ICON_FILE_SIZE)
		return 0;
	// A copy of its own size, so reading past it is seen
	const std::vector<uint8_t> icon(data, data + size);
	std::string error;
	if (!validateIconData(icon.empty() ? NULL : icon.data(), (uint32_t)icon.size(), error))
	{
		FUZZ_CHECK(!error.empty());
		return 0;
	}
	const ICONDIR *directory = (const ICONDIR *)icon.data();
	const std::vector<uint8_t> group = iconGroupFor(icon.data());
	FUZZ_CHECK(group.size() == sizeof(ICONDIR) + directory->idCount * sizeof(GRPICONDIRENTRY));
	return 0;
}
