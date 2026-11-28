/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginDescription.cpp : Reads a new-style plugin's description

#include "core/PluginDescription.h"
#include <algorithm>
#include <set>
#include <stdio.h>

#ifdef _WIN32
#include <windows.h>
#endif

bool IsValidUtf8(const std::string &text)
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

// Setting names, and the values of a choice setting's choices
static bool isValidSettingName(const std::string &name)
{
	if (name.empty() || name.length() > PLUGIN_SETTING_NAME_MAX_LENGTH || name[0] < 'a' || name[0] > 'z')
		return false;
	for (size_t i = 0; i < name.length(); i++)
	{
		const char c = name[i];
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
			return false;
	}
	return true;
}

static bool splitExtensions(const std::string &value, std::vector<std::string> &extensions)
{
	if (!splitGames(value, extensions))
		return false;
	for (size_t i = 0; i < extensions.size(); i++)
	{
		for (size_t j = 0; j < extensions[i].length(); j++)
		{
			const char c = extensions[i][j];
			if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
				return false;
		}
	}
	return true;
}

static bool parseYesNo(const std::string &value, bool &result)
{
	if (value == "yes")
		result = true;
	else if (value == "no")
		result = false;
	else
		return false;
	return true;
}

static std::string toLowerEnglish(const std::string &text)
{
	std::string lower = text;
	for (size_t i = 0; i < lower.size(); i++)
	{
		if (lower[i] >= 'A' && lower[i] <= 'Z')
			lower[i] = (char)(lower[i] - 'A' + 'a');
	}
	return lower;
}

// As plugins are told the language: at most 15 characters, two or three English letters, and then
// parts of one to eight letters and digits, each after a '-'
static bool isLanguageTag(const std::string &text)
{
	if (text.empty() || text.length() > 15)
		return false;
	// A language of two or three letters, as "sv" or "zh", and then parts such as a country, as in "zh-TW",
	// so that a key such as "choice.low.description" isn't taken for a translation
	size_t partStart = 0;
	for (size_t i = 0; i <= text.length(); i++)
	{
		if (i < text.length() && text[i] != '-')
		{
			const char c = text[i];
			const bool bLetter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
			if (!bLetter && !(partStart > 0 && c >= '0' && c <= '9'))
				return false;
			continue;
		}
		const size_t partLength = i - partStart;
		if (partStart == 0 ? partLength < 2 || partLength > 3 : partLength < 1 || partLength > 8)
			return false;
		partStart = i + 1;
	}
	return true;
}

// Whether a key is a field's translation, such as "name.sv" for "name", and if so its language, in lower case
static bool isTranslationOf(const std::string &key, const std::string &field, std::string &language)
{
	if (key.length() <= field.length() + 1 || key.compare(0, field.length(), field) != 0 || key[field.length()] != '.'
		|| !isLanguageTag(key.substr(field.length() + 1)))
		return false;
	language = toLowerEnglish(key.substr(field.length() + 1));
	return true;
}

// Puts a text in a language, if there's a translation for it
static void localizeText(std::string &text, const PluginTranslations &translations, const std::string &language)
{
	PluginTranslations::const_iterator found = translations.find(language);
	const size_t dash = language.find('-');
	if (found == translations.end() && dash != std::string::npos)
		found = translations.find(language.substr(0, dash));
	if (found != translations.end())
		text = found->second;
}

PluginDescription LocalizePluginDescription(const PluginDescription &description, const std::string &language)
{
	const std::string wanted = toLowerEnglish(language);
	PluginDescription localized = description;
	localizeText(localized.name, description.names, wanted);
	localizeText(localized.description, description.descriptions, wanted);
	for (size_t i = 0; i < localized.settings.size(); i++)
	{
		PluginSetting &setting = localized.settings[i];
		localizeText(setting.label, setting.labels, wanted);
		localizeText(setting.description, setting.descriptions, wanted);
		for (size_t j = 0; j < setting.choices.size(); j++)
			localizeText(setting.choices[j].label, setting.choices[j].labels, wanted);
	}
	return localized;
}

// The translations of a setting's choices, by the choice's name, until the setting has been read, as they may come before the choice
typedef std::map<std::string, PluginTranslations> ChoiceTranslations;

// Reads one field of a [setting] section into the setting. Unknown fields are left for later versions of MPQDraft.
static bool parseSettingField(PluginSetting &setting, std::set<std::string> &seen, ChoiceTranslations &choiceLabels, const std::string &key, const std::string &value, std::string &error)
{
	const std::string where = "The plugin's setting '" + setting.name + "'";
	const bool bChoice = key.compare(0, 7, "choice.") == 0;

	// A translation of the label, the description or a choice. A choice's name has no '.', so what follows one is a language.
	std::string language, choiceName;
	PluginTranslations *lpTranslations = NULL;
	if (isTranslationOf(key, "label", language))
		lpTranslations = &setting.labels;
	else if (isTranslationOf(key, "description", language))
		lpTranslations = &setting.descriptions;
	else if (bChoice && key.find('.', 7) != std::string::npos)
	{
		choiceName = key.substr(7, key.find('.', 7) - 7);
		if (isValidSettingName(choiceName))
		{
			if (!isTranslationOf(key, "choice." + choiceName, language))
				return true;  // A key under the choice, left for later versions of MPQDraft
			lpTranslations = &choiceLabels[choiceName];
		}
	}
	if (lpTranslations)
	{
		if (!seen.insert(key.substr(0, key.length() - language.length()) + language).second)
		{
			error = where + " gives '" + key + "' more than once.";
			return false;
		}
		// An empty one is as good as none
		if (!value.empty())
			(*lpTranslations)[language] = value;
		return true;
	}
	if (!bChoice && key != "type" && key != "label" && key != "description" && key != "required" && key != "default" && key != "extensions")
		return true;

	if (!seen.insert(key).second)
	{
		error = where + " gives '" + key + "' more than once.";
		return false;
	}

	if (key == "type")
	{
		if (value == "file") setting.type = PluginSetting::File;
		else if (value == "text") setting.type = PluginSetting::Text;
		else if (value == "bool") setting.type = PluginSetting::Bool;
		else if (value == "choice") setting.type = PluginSetting::Choice;
		else
		{
			error = where + " has the type '" + value + "', which this version of MPQDraft doesn't know.";
			return false;
		}
	}
	else if (key == "label")
		setting.label = value;
	else if (key == "description")
		setting.description = value;
	else if (key == "required")
	{
		if (!parseYesNo(value, setting.required))
		{
			error = where + " gives 'required' as '" + value + "', rather than 'yes' or 'no'.";
			return false;
		}
	}
	else if (key == "default")
		setting.defaultValue = value;
	else if (key == "extensions")
	{
		if (!splitExtensions(value, setting.extensions))
		{
			error = where + " has an extension that isn't only English letters and digits, without a '.'.";
			return false;
		}
	}
	else
	{
		PluginSettingChoice choice;
		choice.value = key.substr(7);
		choice.label = value;
		if (!isValidSettingName(choice.value) || choice.label.empty())
		{
			error = where + " has the choice '" + choice.value + "', which needs a label, and a name like a setting's.";
			return false;
		}
		setting.choices.push_back(choice);
	}
	return true;
}

// Checks a setting once its section has been read, and fills in its default
static bool checkSetting(PluginSetting &setting, const std::set<std::string> &seen, const ChoiceTranslations &choiceLabels, std::string &error)
{
	const std::string where = "The plugin's setting '" + setting.name + "'";
	for (ChoiceTranslations::const_iterator translated = choiceLabels.begin(); translated != choiceLabels.end(); ++translated)
	{
		bool bFound = false;
		for (size_t i = 0; i < setting.choices.size(); i++)
		{
			if (setting.choices[i].value == translated->first)
			{
				setting.choices[i].labels = translated->second;
				bFound = true;
			}
		}
		if (!bFound)
		{
			error = where + " translates the choice '" + translated->first + "', which it hasn't got.";
			return false;
		}
	}
	if (!seen.count("type"))
	{
		error = where + " has no 'type'.";
		return false;
	}
	if (setting.label.empty())
	{
		error = where + " has no 'label'.";
		return false;
	}
	if (!setting.extensions.empty() && setting.type != PluginSetting::File)
	{
		error = where + " has 'extensions', which only file settings can have.";
		return false;
	}
	if (!setting.choices.empty() && setting.type != PluginSetting::Choice)
	{
		error = where + " has choices, which only choice settings can have.";
		return false;
	}

	switch (setting.type)
	{
	case PluginSetting::File:
		if (seen.count("default"))
		{
			error = where + " is a file, which can't have a 'default'.";
			return false;
		}
		break;
	case PluginSetting::Bool:
	{
		if (seen.count("required"))
		{
			error = where + " is yes or no, which always has a value, so it can't have 'required'.";
			return false;
		}
		bool bDefault = false;
		if (seen.count("default") && !parseYesNo(setting.defaultValue, bDefault))
		{
			error = where + " gives 'default' as '" + setting.defaultValue + "', rather than 'yes' or 'no'.";
			return false;
		}
		setting.defaultValue = bDefault ? "1" : "0";
		break;
	}
	case PluginSetting::Choice:
	{
		if (setting.choices.empty())
		{
			error = where + " is a choice, but has no choices.";
			return false;
		}
		bool bFound = !seen.count("default");
		for (size_t i = 0; i < setting.choices.size(); i++)
			bFound = bFound || setting.choices[i].value == setting.defaultValue;
		if (!bFound)
		{
			error = where + " has the default '" + setting.defaultValue + "', which isn't one of its choices.";
			return false;
		}
		break;
	}
	case PluginSetting::Text:
		break;
	}
	return true;
}

// The 'mpqdraft' date of a description, from before its first section, or 0 if it has none or
// it isn't a date. The description is read in full afterwards, which finds what's wrong with it.
static uint32_t neededMPQDraftVersion(const std::string &text, size_t position)
{
	uint32_t needed = 0;
	while (position <= text.size())
	{
		size_t end = text.find('\n', position);
		if (end == std::string::npos)
			end = text.size();
		const std::string line = trim(text.substr(position, end - position));
		position = end + 1;

		if (!line.empty() && line[0] == '[')
			break;
		const size_t equals = line.find('=');
		uint32_t date = 0;
		if (equals != std::string::npos && line[0] != ';' && line[0] != '#' && trim(line.substr(0, equals)) == "mpqdraft"
			&& parseDate(trim(line.substr(equals + 1)), date) && date > needed)
			needed = date;
	}
	return needed;
}

bool ParsePluginDescription(const std::string &text, uint32_t mpqdraftVersion, PluginDescription &description, std::string &error)
{
	description = PluginDescription();
	error.clear();

	if (!IsValidUtf8(text))
	{
		error = "The plugin's description isn't valid UTF-8 text.";
		return false;
	}

	// Notepad starts UTF-8 files with a byte order mark
	size_t position = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;

	// A plugin for a later MPQDraft can have what this one doesn't know, so that's what it's told,
	// whatever else it would find wrong
	const uint32_t needed = neededMPQDraftVersion(text, position);
	if (needed > mpqdraftVersion)
	{
		error = "The plugin needs MPQDraft from " + formatDate(needed) + " or later.";
		return false;
	}

	std::set<std::string> seen;
	// The section being read: none, a setting, or one this version doesn't know of, which is skipped
	enum { TOP, SETTING, OTHER } section = TOP;
	std::set<std::string> seenInSetting;
	ChoiceTranslations choiceLabels;
	std::set<std::string> settingNames;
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

		// A section ends the one before it
		if (line[0] == '[')
		{
			if (section == SETTING && !checkSetting(description.settings.back(), seenInSetting, choiceLabels, error))
				return false;

			const std::string header = line[line.size() - 1] == ']' ? trim(line.substr(1, line.size() - 2)) : std::string();
			if (header != "setting" && header.compare(0, 8, "setting ") != 0)
			{
				section = OTHER;
				continue;
			}

			PluginSetting setting;
			setting.name = trim(header.substr(7));
			if (!isValidSettingName(setting.name))
			{
				error = "The plugin's setting '" + setting.name + "' needs a name of at most " + std::to_string(PLUGIN_SETTING_NAME_MAX_LENGTH)
					+ " lower-case English letters, digits and '_', starting with a letter.";
				return false;
			}
			if (!settingNames.insert(setting.name).second)
			{
				error = "The plugin declares the setting '" + setting.name + "' more than once.";
				return false;
			}
			if (description.settings.size() >= PLUGIN_MAX_SETTINGS)
			{
				error = "The plugin has more than " + std::to_string(PLUGIN_MAX_SETTINGS) + " settings.";
				return false;
			}
			description.settings.push_back(setting);
			seenInSetting.clear();
			choiceLabels.clear();
			section = SETTING;
			continue;
		}
		if (section == OTHER)
			continue;

		const size_t equals = line.find('=');
		if (equals == std::string::npos)
		{
			error = "Line " + std::to_string(lineNumber) + " of the plugin's description has no '='.";
			return false;
		}

		const std::string key = trim(line.substr(0, equals));
		const std::string value = trim(line.substr(equals + 1));

		if (section == SETTING)
		{
			if (!parseSettingField(description.settings.back(), seenInSetting, choiceLabels, key, value, error))
				return false;
			continue;
		}

		// A translation of the name or the description
		std::string language;
		const bool bName = isTranslationOf(key, "name", language);
		if (bName || isTranslationOf(key, "description", language))
		{
			if (!seen.insert((bName ? "name." : "description.") + language).second)
			{
				error = "The plugin's description gives '" + key + "' more than once.";
				return false;
			}
			if (bName && value.length() > PLUGIN_NAME_MAX_LENGTH)
			{
				error = "The plugin's name in '" + key + "' is longer than " + std::to_string(PLUGIN_NAME_MAX_LENGTH) + " bytes.";
				return false;
			}
			// An empty one is as good as none
			if (!value.empty())
				(bName ? description.names : description.descriptions)[language] = value;
			continue;
		}

		std::string *lpField = NULL;
		if (key == "id") lpField = &description.id;
		else if (key == "name") lpField = &description.name;
		else if (key == "version") lpField = &description.version;
		else if (key == "author") lpField = &description.author;
		else if (key == "description") lpField = &description.description;
		else if (key != "games" && key != "mpqdraft" && key != "after" && key != "needs" && key != "conflicts")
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
		else if (key == "after" || key == "needs" || key == "conflicts")
		{
			std::vector<std::string> &others = key == "after" ? description.after : key == "needs" ? description.needs : description.conflicts;
			bool bValid = splitGames(value, others);
			for (size_t i = 0; bValid && i < others.size(); i++)
				bValid = isValidID(others[i]);
			if (!bValid)
			{
				error = "The plugin's description gives '" + key + "' as '" + value + "', which isn't a list of plugin IDs with commas between them.";
				return false;
			}
		}
		else if (!parseDate(value, description.minMPQDraftVersion))
		{
			error = "The plugin's description gives 'mpqdraft' as '" + value + "', which isn't a date written as YYYYMMDD.";
			return false;
		}
	}

	if (section == SETTING && !checkSetting(description.settings.back(), seenInSetting, choiceLabels, error))
		return false;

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
	for (int i = 0; i < 3; i++)
	{
		const std::vector<std::string> &others = i == 0 ? description.after : i == 1 ? description.needs : description.conflicts;
		if (std::find(others.begin(), others.end(), description.id) != others.end())
		{
			error = std::string("The plugin's description names the plugin itself in '") + (i == 0 ? "after" : i == 1 ? "needs" : "conflicts") + "'.";
			return false;
		}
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

// The plugin's name for an error, in quotes
static std::string quoted(const std::string &name)
{
	return "'" + name + "'";
}

bool OrderPlugins(const std::vector<const PluginDescription *> &plugins, std::vector<size_t> &order, CoreMessage &error,
	const std::map<std::string, std::string> &knownNames)
{
	const size_t nPlugins = plugins.size();
	error.clear();
	order.clear();
	for (size_t i = 0; i < nPlugins; i++)
		order.push_back(i);

	std::map<std::string, size_t> placeOf;
	for (size_t i = 0; i < nPlugins; i++)
	{
		if (plugins[i])
			placeOf.insert(std::make_pair(plugins[i]->id, i));
	}

	// The plugins each has to come after, by their places
	std::vector<std::vector<size_t> > before(nPlugins);
	for (size_t i = 0; i < nPlugins; i++)
	{
		if (!plugins[i])
			continue;
		const PluginDescription &plugin = *plugins[i];

		for (size_t j = 0; j < plugin.conflicts.size(); j++)
		{
			std::map<std::string, size_t>::const_iterator other = placeOf.find(plugin.conflicts[j]);
			if (other != placeOf.end() && other->second != i)
			{
				error = CoreMessage(CoreMessageCode::PluginsConflict, {plugin.name, plugins[other->second]->name});
				return false;
			}
		}

		for (size_t j = 0; j < plugin.needs.size(); j++)
		{
			std::map<std::string, size_t>::const_iterator other = placeOf.find(plugin.needs[j]);
			if (other == placeOf.end())
			{
				std::map<std::string, std::string>::const_iterator known = knownNames.find(plugin.needs[j]);
				error = known != knownNames.end() ? CoreMessage(CoreMessageCode::PluginNeedsUnselected, {plugin.name, known->second})
					: CoreMessage(CoreMessageCode::PluginNeedsMissing, {plugin.name, plugin.needs[j]});
				return false;
			}
			if (other->second != i)
				before[i].push_back(other->second);
		}

		for (size_t j = 0; j < plugin.after.size(); j++)
		{
			std::map<std::string, size_t>::const_iterator other = placeOf.find(plugin.after[j]);
			if (other != placeOf.end() && other->second != i)
				before[i].push_back(other->second);
		}
	}

	// Each time, the first one in the order given whose turn it can be
	std::vector<bool> placed(nPlugins, false);
	std::vector<size_t> result;
	while (result.size() < nPlugins)
	{
		size_t next = nPlugins;
		for (size_t i = 0; i < nPlugins && next == nPlugins; i++)
		{
			bool bCanBeNext = !placed[i];
			for (size_t j = 0; bCanBeNext && j < before[i].size(); j++)
				bCanBeNext = placed[before[i][j]];
			if (bCanBeNext)
				next = i;
		}
		if (next == nPlugins)
			break;
		placed[next] = true;
		result.push_back(next);
	}

	if (result.size() == nPlugins)
	{
		order = result;
		return true;
	}

	// Those left wait for each other in a circle, or for those that do. The latter aren't to blame: nothing left waits for them.
	std::vector<bool> stuck(nPlugins);
	for (size_t i = 0; i < nPlugins; i++)
		stuck[i] = !placed[i];
	for (bool bRemoved = true; bRemoved;)
	{
		bRemoved = false;
		for (size_t i = 0; i < nPlugins; i++)
		{
			if (!stuck[i])
				continue;
			bool bWaitedFor = false;
			for (size_t j = 0; j < nPlugins && !bWaitedFor; j++)
				bWaitedFor = stuck[j] && std::find(before[j].begin(), before[j].end(), i) != before[j].end();
			if (!bWaitedFor)
			{
				stuck[i] = false;
				bRemoved = true;
			}
		}
	}

	std::vector<std::string> names;
	for (size_t i = 0; i < nPlugins; i++)
	{
		if (stuck[i])
			names.push_back(quoted(plugins[i]->name));
	}
	std::string list;
	for (size_t i = 0; i < names.size(); i++)
		list += (i == 0 ? "" : ", ") + names[i];
	error = CoreMessage(CoreMessageCode::PluginsInACircle, {list});
	return false;
}
