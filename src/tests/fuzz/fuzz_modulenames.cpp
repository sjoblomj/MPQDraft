/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// fuzz_modulenames.cpp : The names of plugins' modules, as a SEMPQ carries
// them, in the code pages whose letters can have a backslash as a byte

#include "fuzz.h"

#include "core/ModuleNames.h"

#include <map>
#include <set>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	const std::string text = fuzzText(data, size);
	for (unsigned int codePage : { 1252u, 932u, 936u, 949u, 950u })
	{
		const std::map<ModuleKey, std::string> names = ParseModuleNames(text, codePage);

		// Every name read is safe, and is read the same once written again
		std::vector<NamedModule> modules;
		std::set<std::string> usedPaths;
		for (const auto &name : names)
		{
			FUZZ_CHECK(IsSafeModuleName(name.second, codePage));
			NamedModule module;
			module.key = name.first;
			module.path = name.second;
			modules.push_back(module);
			const std::string path = ModuleUnpackPath("base", name.first, name.second, usedPaths);
			FUZZ_CHECK(path.compare(0, 5, "base\\") == 0);
		}
		FUZZ_CHECK(ParseModuleNames(FormatModuleNames(modules, codePage), codePage) == names);
	}
	return 0;
}
