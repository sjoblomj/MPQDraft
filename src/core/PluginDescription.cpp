/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginDescription.cpp : Reads a new-style plugin's description

#include "PluginDescription.h"
#include <set>
#include <stdio.h>

#ifdef _WIN32
#include <windows.h>
#endif

// Whether text is valid UTF-8, without overlong forms or surrogates
static bool isValidUtf8(const std::string &text)
{
	size_t i = 0;
	while (i < text.size())
	{
		const unsigned char c = (unsigned char)text[i];
		size_t length;
		uint32_t codePoint;
		if (c < 0x80)
		{
			i++;
			continue;
		}
		else if ((c & 0xE0) == 0xC0) { length = 2; codePoint = c & 0x1F; }
		else if ((c & 0xF0) == 0xE0) { length = 3; codePoint = c & 0x0F; }
		else if ((c & 0xF8) == 0xF0) { length = 4; codePoint = c & 0x07; }
		else
			return false;

		if (i + length > text.size())
			return false;
		for (size_t j = 1; j < length; j++)
		{
			const unsigned char next = (unsigned char)text[i + j];
			if ((next & 0xC0) != 0x80)
				return false;
			codePoint = (codePoint << 6) | (next & 0x3F);
		}

		static const uint32_t smallest[] = { 0, 0, 0x80, 0x800, 0x10000 };
		if (codePoint < smallest[length] || codePoint > 0x10FFFF || (codePoint >= 0xD800 && codePoint <= 0xDFFF))
			return false;
		i += length;
	}
	return true;
}

static std::string trim(const std::string &text)
{
	const char *spaces = " \t\r";
	const size_t first = text.find_first_not_of(spaces);
	if (first == std::string::npos)
		return std::string();
	return text.substr(first, text.find_last_not_of(spaces) - first + 1);
}

static bool isValidID(const std::string &id)
{
	if (id.empty() || id.length() > PLUGIN_ID_MAX_LENGTH)
		return false;
	for (size_t i = 0; i < id.length(); i++)
	{
		const char c = id[i];
		const bool bLetterOrDigit = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
		if (!bLetterOrDigit && (i == 0 || (c != '.' && c != '-' && c != '_')))
			return false;
	}
	return true;
}

// Reads a date written as YYYYMMDD
static bool parseDate(const std::string &text, uint32_t &date)
{
	if (text.length() != 8)
		return false;
	uint32_t value = 0;
	for (size_t i = 0; i < text.length(); i++)
	{
		if (text[i] < '0' || text[i] > '9')
			return false;
		value = value * 10 + (uint32_t)(text[i] - '0');
	}
	const uint32_t month = value / 100 % 100, day = value % 100;
	if (month < 1 || month > 12 || day < 1 || day > 31)
		return false;
	date = value;
	return true;
}

static std::string formatDate(uint32_t date)
{
	char szDate[16];
	snprintf(szDate, sizeof(szDate), "%04u-%02u-%02u", (unsigned)(date / 10000), (unsigned)(date / 100 % 100), (unsigned)(date % 100));
	return szDate;
}

static bool splitGames(const std::string &value, std::vector<std::string> &games)
{
	games.clear();
	size_t start = 0;
	for (;;)
	{
		const size_t comma = value.find(',', start);
		const std::string game = trim(value.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
		if (game.empty())
			return false;
		games.push_back(game);
		if (comma == std::string::npos)
			return true;
		start = comma + 1;
	}
}

bool ParsePluginDescription(const std::string &text, uint32_t mpqdraftVersion, PluginDescription &description, std::string &error)
{
	description = PluginDescription();
	error.clear();

	if (!isValidUtf8(text))
	{
		error = "The plugin's description isn't valid UTF-8 text.";
		return false;
	}

	// Notepad starts UTF-8 files with a byte order mark
	size_t position = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;

	std::set<std::string> seen;
	bool bInSection = false;
	int lineNumber = 0;
	while (position <= text.size())
	{
		size_t end = text.find('\n', position);
		if (end == std::string::npos)
			end = text.size();
		const std::string line = trim(text.substr(position, end - position));
		position = end + 1;
		lineNumber++;

		if (line.empty() || line[0] == ';' || line[0] == '#')
			continue;

		// Sections are for settings, which this version doesn't read yet
		if (line[0] == '[')
		{
			bInSection = true;
			continue;
		}
		if (bInSection)
			continue;

		const size_t equals = line.find('=');
		if (equals == std::string::npos)
		{
			error = "Line " + std::to_string(lineNumber) + " of the plugin's description has no '='.";
			return false;
		}

		const std::string key = trim(line.substr(0, equals));
		const std::string value = trim(line.substr(equals + 1));

		std::string *lpField = NULL;
		if (key == "id") lpField = &description.id;
		else if (key == "name") lpField = &description.name;
		else if (key == "version") lpField = &description.version;
		else if (key == "author") lpField = &description.author;
		else if (key == "description") lpField = &description.description;
		else if (key != "games" && key != "mpqdraft")
			continue;  // Unknown fields are left for later versions of MPQDraft

		if (!seen.insert(key).second)
		{
			error = "The plugin's description gives '" + key + "' more than once.";
			return false;
		}

		if (lpField)
			*lpField = value;
		else if (key == "games")
		{
			if (!splitGames(value, description.games))
			{
				error = "The plugin's description has an empty name in 'games'.";
				return false;
			}
		}
		else if (!parseDate(value, description.minMPQDraftVersion))
		{
			error = "The plugin's description gives 'mpqdraft' as '" + value + "', which isn't a date written as YYYYMMDD.";
			return false;
		}
	}

	if (description.id.empty())
	{
		error = "The plugin's description has no 'id'.";
		return false;
	}
	if (!isValidID(description.id))
	{
		error = "The plugin's 'id' may only have lower-case English letters, digits, and '.', '-' and '_' after the first letter or digit, and be at most "
			+ std::to_string(PLUGIN_ID_MAX_LENGTH) + " long.";
		return false;
	}
	if (description.name.empty())
	{
		error = "The plugin's description has no 'name'.";
		return false;
	}
	if (description.name.length() > PLUGIN_NAME_MAX_LENGTH)
	{
		error = "The plugin's name is longer than " + std::to_string(PLUGIN_NAME_MAX_LENGTH) + " bytes.";
		return false;
	}
	if (description.minMPQDraftVersion > mpqdraftVersion)
	{
		error = "The plugin needs MPQDraft from " + formatDate(description.minMPQDraftVersion) + " or later.";
		return false;
	}
	return true;
}

#ifdef _WIN32
bool ReadPluginDescriptionText(const std::string &path, bool &found, std::string &text)
{
	found = false;
	text.clear();

	// As data, so none of the plugin's code runs, not even DllMain
	HMODULE hModule = LoadLibraryExA(path.c_str(), NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
	if (!hModule)
		return false;

	bool bResult = true;
	HRSRC hResource = FindResourceA(hModule, PLUGIN_DESCRIPTION_RESOURCE, MAKEINTRESOURCEA(10));  // RT_RCDATA
	if (hResource)
	{
		const DWORD nSize = SizeofResource(hModule, hResource);
		HGLOBAL hData = LoadResource(hModule, hResource);
		const void *lpData = hData ? LockResource(hData) : NULL;
		if (!lpData || nSize > PLUGIN_DESCRIPTION_MAX_SIZE)
			bResult = false;
		else
		{
			text.assign((const char *)lpData, nSize);
			found = true;
		}
	}

	FreeLibrary(hModule);
	return bResult;
}
#endif
