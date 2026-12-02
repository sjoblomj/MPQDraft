/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// fuzz_description.cpp : A plugin's description, as its DLL gives it, read
// and then localized, and its plugin put in order with itself

#include "fuzz.h"

#include "core/CoreMessage.h"
#include "core/PluginDescription.h"

#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	const std::string text = fuzzText(data, size);
	PluginDescription description;
	std::string error;
	// A version late enough that a description is never refused for being newer
	if (!ParsePluginDescription(text, 99991231, description, error))
	{
		FUZZ_CHECK(!error.empty());
		return 0;
	}
	FUZZ_CHECK(IsValidUtf8(description.name));
	FUZZ_CHECK(!description.id.empty() && description.id.size() <= PLUGIN_ID_MAX_LENGTH);
	FUZZ_CHECK(description.settings.size() <= PLUGIN_MAX_SETTINGS);

	for (const char *language : { "sv", "zh-CN", "ko", "" })
	{
		const PluginDescription localized = LocalizePluginDescription(description, language);
		FUZZ_CHECK(localized.id == description.id);
		FUZZ_CHECK(localized.settings.size() == description.settings.size());
	}

	// Alone, and with a plugin that names it in every way
	std::vector<size_t> order;
	CoreMessage message;
	OrderPlugins({ &description }, order, message);
	PluginDescription other;
	other.id = "fuzz.other";
	other.name = "Other";
	other.after.push_back(description.id);
	other.needs.push_back(description.id);
	OrderPlugins({ &description, &other }, order, message);
	return 0;
}
