/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// fuzz_peresources.cpp : A DLL or program, read for its resources as MPQDraft
// reads them elsewhere than on Windows: a plugin's description, a program's
// version, and a SEMPQ's stub data. The reader takes a path, so each input is
// written to a file first.

#include "fuzz.h"

#include "core/PEResources.h"
#include "core/PluginDescription.h"

#include <filesystem>
#include <unistd.h>

static std::string inputPath()
{
	static const std::string path = (std::filesystem::temp_directory_path()
		/ ("mpqdraft-fuzz-pe-" + std::to_string(getpid()) + ".dll")).string();
	return path;
}

static void removeInput()
{
	std::error_code error;
	std::filesystem::remove(inputPath(), error);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	// The path first, so it's still there when the file is removed at exit
	const std::string path = inputPath();
	static const bool removedAtExit = atexit(removeInput) == 0;
	(void)removedAtExit;

	FILE *file = fopen(path.c_str(), "wb");
	FUZZ_CHECK(file);
	FUZZ_CHECK(size == 0 || fwrite(data, 1, size, file) == size);
	fclose(file);

	bool found = false;
	std::string text;
	CoreMessage error;
	if (!ReadPluginDescriptionText(path, found, text, error))
		FUZZ_CHECK(!error.empty());
	else if (found)
	{
		FUZZ_CHECK(text.size() <= PLUGIN_DESCRIPTION_MAX_SIZE);
		PluginDescription description;
		ParsePluginDescription(text, 99991231, description, error);
	}

	readPEVersion(path);
	hasPEResourceOfType(path, 14);  // RT_GROUP_ICON

	PEResourceLocation location;
	if (findPEResource(path, "BIN", "STUBDATA", found, location) && found)
		FUZZ_CHECK(location.size <= (uint32_t)size && location.fileOffset <= (uint32_t)size - location.size);
	std::string resource;
	if (readPEResource(path, 14, 1, 1024 * 1024, found, resource) && found)  // RT_GROUP_ICON
		FUZZ_CHECK(resource.size() <= size);
	return 0;
}
