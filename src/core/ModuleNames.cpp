/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// ModuleNames.cpp : The file names of plugins' modules in SEMPQs

#include "core/ModuleNames.h"
#include "core/CodePageText.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The longest name kept, so that a path with the folders above it stays within MAX_PATH
#define MAX_MODULE_NAME 128

// By character, as the second byte of a letter can be a backslash
static std::string fileNameOf(const std::string &path, unsigned int codePage)
{
	const size_t slash = findLastCharacterOf(path, "\\/", codePage);
	return slash == std::string::npos ? path : path.substr(slash + 1);
}

static std::string hex(uint32_t value)
{
	char szHex[16];
	snprintf(szHex, sizeof(szHex), "%08X", (unsigned)value);
	return szHex;
}

static bool parseHex(const std::string &text, uint32_t &value)
{
	if (text.empty() || text.size() > 8)
		return false;
	char *lpEnd = NULL;
	const unsigned long parsed = strtoul(text.c_str(), &lpEnd, 16);
	if (*lpEnd)
		return false;
	value = (uint32_t)parsed;
	return true;
}

std::string FormatModuleNames(const std::vector<NamedModule> &modules, unsigned int codePage)
{
	std::string text;
	for (size_t i = 0; i < modules.size(); i++)
		text += hex(modules[i].key.first) + " " + hex(modules[i].key.second) + " " + fileNameOf(modules[i].path, codePage) + "\n";
	return text;
}

std::map<ModuleKey, std::string> ParseModuleNames(const std::string &text, unsigned int codePage)
{
	std::map<ModuleKey, std::string> names;
	size_t position = 0;
	while (position < text.size())
	{
		size_t end = text.find('\n', position);
		if (end == std::string::npos)
			end = text.size();
		const std::string line = text.substr(position, end - position);
		position = end + 1;

		// The name is the rest of the line, as it may have spaces
		const size_t first = line.find(' ');
		const size_t second = first == std::string::npos ? std::string::npos : line.find(' ', first + 1);
		if (second == std::string::npos)
			continue;
		uint32_t dwComponentID, dwModuleID;
		const std::string name = line.substr(second + 1);
		if (!parseHex(line.substr(0, first), dwComponentID) || !parseHex(line.substr(first + 1, second - first - 1), dwModuleID)
			|| !IsSafeModuleName(name, codePage))
			continue;
		names[ModuleKey(dwComponentID, dwModuleID)] = name;
	}
	return names;
}

bool IsSafeModuleName(const std::string &name, unsigned int codePage)
{
	if (name.empty() || name.size() > MAX_MODULE_NAME || name == "." || name == "..")
		return false;
	// By character, as the second byte of a letter can be one of these
	size_t last = 0;
	for (size_t i = 0; i < name.size(); i += characterLengthAt(name, i, codePage))
	{
		const unsigned char c = (unsigned char)name[i];
		if (c < 32 || strchr("\\/:<>\"|?*", c))
			return false;
		last = i;
	}
	// Windows drops these from the end of a name, which could make two names one
	return last + 1 < name.size() || (name[last] != ' ' && name[last] != '.');
}

static std::string lowerAscii(std::string text)
{
	for (size_t i = 0; i < text.size(); i++)
	{
		if (text[i] >= 'A' && text[i] <= 'Z')
			text[i] = (char)(text[i] - 'A' + 'a');
	}
	return text;
}

std::string ModuleUnpackPath(const std::string &baseFolder, ModuleKey key, const std::string &name,
                             std::set<std::string> &usedPaths)
{
	const std::string pluginFolder = baseFolder + "\\" + hex(key.first);
	std::string path = pluginFolder + "\\" + name;
	if (usedPaths.count(lowerAscii(path)))
		path = pluginFolder + "\\" + hex(key.second) + "\\" + name;
	usedPaths.insert(lowerAscii(path));
	return path;
}
