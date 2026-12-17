/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginDescription.cpp : Reads a new-style plugin's description

#include "core/PluginDescription.h"
#include "core/CodePageText.h"
#include <set>
#include <stdio.h>

#include "core/System.h"
#include <algorithm>
#include "core/LaunchErrors.h"
#include "core/TextEncoding.h"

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
	language = toLowerAscii(key.substr(field.length() + 1), CODE_PAGE_UTF8);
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
	const std::string wanted = toLowerAscii(language, CODE_PAGE_UTF8);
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
static bool parseSettingField(PluginSetting &setting, std::set<std::string> &seen, ChoiceTranslations &choiceLabels, const std::string &key, const std::string &value, CoreMessage &error)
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
			error = CoreMessage::plain(where + " gives '" + key + "' more than once.");
			return false;
		}
		// An empty one is as good as none
		if (!value.empty())
			(*lpTranslations)[language] = value;
		return true;
	}
	if (!bChoice && key != "type" && key != "label" && key != "description" && key != "required" && key != "default" && key != "extensions" && key != "enabled_if")
		return true;

	if (!seen.insert(key).second)
	{
		error = CoreMessage::plain(where + " gives '" + key + "' more than once.");
		return false;
	}

	if (key == "type")
	{
		if (value == "file") setting.type = PluginSetting::File;
		else if (value == "text") setting.type = PluginSetting::Text;
		else if (value == "bool") setting.type = PluginSetting::Bool;
		else if (value == "choice") setting.type = PluginSetting::Choice;
		else if (value == "output") setting.type = PluginSetting::Output;
		else
		{
			error = CoreMessage::plain(where + " has the type '" + value + "', which this version of MPQDraft doesn't know.");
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
			error = CoreMessage::plain(where + " gives 'required' as '" + value + "', rather than 'yes' or 'no'.");
			return false;
		}
	}
	else if (key == "default")
		setting.defaultValue = value;
	else if (key == "extensions")
	{
		if (!splitExtensions(value, setting.extensions))
		{
			error = CoreMessage::plain(where + " has an extension that isn't only English letters and digits, without a '.'.");
			return false;
		}
	}
	else if (key == "enabled_if")
	{
		// What the values may be is checked once every setting has been read, as the other may come later
		const size_t colon = value.find(':');
		if (colon != std::string::npos)
			setting.enabledBy = trim(value.substr(0, colon));
		if (setting.enabledBy.empty() || !splitGames(value.substr(colon + 1), setting.enabledValues))
		{
			error = CoreMessage::plain(where + " gives 'enabled_if' as '" + value + "', rather than a setting, a ':', and its values separated by commas.");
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
			error = CoreMessage::plain(where + " has the choice '" + choice.value + "', which needs a label, and a name like a setting's.");
			return false;
		}
		setting.choices.push_back(choice);
	}
	return true;
}

// Checks a setting once its section has been read, and fills in its default
static bool checkSetting(PluginSetting &setting, const std::set<std::string> &seen, const ChoiceTranslations &choiceLabels, CoreMessage &error)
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
			error = CoreMessage::plain(where + " translates the choice '" + translated->first + "', which it hasn't got.");
			return false;
		}
	}
	if (!seen.count("type"))
	{
		error = CoreMessage::plain(where + " has no 'type'.");
		return false;
	}
	if (setting.label.empty())
	{
		error = CoreMessage::plain(where + " has no 'label'.");
		return false;
	}
	if (!setting.extensions.empty() && setting.type != PluginSetting::File && setting.type != PluginSetting::Output)
	{
		error = CoreMessage::plain(where + " has 'extensions', which only file and output settings can have.");
		return false;
	}
	if (!setting.choices.empty() && setting.type != PluginSetting::Choice)
	{
		error = CoreMessage::plain(where + " has choices, which only choice settings can have.");
		return false;
	}

	switch (setting.type)
	{
	case PluginSetting::File:
		if (seen.count("default"))
		{
			error = CoreMessage::plain(where + " is a file, which can't have a 'default'.");
			return false;
		}
		break;
	case PluginSetting::Bool:
	{
		if (seen.count("required"))
		{
			error = CoreMessage::plain(where + " is yes or no, which always has a value, so it can't have 'required'.");
			return false;
		}
		// Also as the plugin is given it, "1" or "0"
		bool bDefault = setting.defaultValue == "1";
		if (seen.count("default") && setting.defaultValue != "1" && setting.defaultValue != "0" && !parseYesNo(setting.defaultValue, bDefault))
		{
			error = CoreMessage::plain(where + " gives 'default' as '" + setting.defaultValue + "', rather than 'yes' or 'no'.");
			return false;
		}
		setting.defaultValue = bDefault ? "1" : "0";
		break;
	}
	case PluginSetting::Choice:
	{
		if (setting.choices.empty())
		{
			error = CoreMessage::plain(where + " is a choice, but has no choices.");
			return false;
		}
		bool bFound = !seen.count("default");
		for (size_t i = 0; i < setting.choices.size(); i++)
			bFound = bFound || setting.choices[i].value == setting.defaultValue;
		if (!bFound)
		{
			error = CoreMessage::plain(where + " has the default '" + setting.defaultValue + "', which isn't one of its choices.");
			return false;
		}
		break;
	}
	case PluginSetting::Text:
	case PluginSetting::Output:
		break;
	}
	return true;
}

static const PluginSetting *findSetting(const std::vector<PluginSetting> &settings, const std::string &name)
{
	for (size_t i = 0; i < settings.size(); i++)
	{
		if (settings[i].name == name)
			return &settings[i];
	}
	return NULL;
}

// Checks what the settings depend on, once all have been read, and writes yes and no as plugins are given them
static bool checkDependencies(std::vector<PluginSetting> &settings, CoreMessage &error)
{
	for (size_t i = 0; i < settings.size(); i++)
	{
		PluginSetting &setting = settings[i];
		if (setting.enabledBy.empty())
			continue;
		const std::string where = "The plugin's setting '" + setting.name + "'";
		const PluginSetting *lpOther = findSetting(settings, setting.enabledBy);
		if (!lpOther)
		{
			error = CoreMessage::plain(where + " depends on the setting '" + setting.enabledBy + "', which the plugin hasn't got.");
			return false;
		}
		if (lpOther->type != PluginSetting::Bool && lpOther->type != PluginSetting::Choice)
		{
			error = CoreMessage::plain(where + " depends on the setting '" + setting.enabledBy + "', which is neither yes or no nor a choice.");
			return false;
		}
		for (size_t j = 0; j < setting.enabledValues.size(); j++)
		{
			std::string &value = setting.enabledValues[j];
			bool bFound = false;
			if (lpOther->type == PluginSetting::Bool)
			{
				bool bYes = value == "1";
				bFound = value == "1" || value == "0" || parseYesNo(value, bYes);
				if (bFound)
					value = bYes ? "1" : "0";
			}
			for (size_t k = 0; k < lpOther->choices.size(); k++)
				bFound = bFound || lpOther->choices[k].value == value;
			if (!bFound)
			{
				error = CoreMessage::plain(where + " depends on the setting '" + setting.enabledBy + "' being '" + value + "', which it can't be.");
				return false;
			}
		}
	}

	// Following what each depends on ends within as many steps as there are settings, unless they go in a circle
	for (size_t i = 0; i < settings.size(); i++)
	{
		const PluginSetting *lpSetting = &settings[i];
		for (size_t nSteps = 0; !lpSetting->enabledBy.empty(); nSteps++)
		{
			if (nSteps == settings.size())
			{
				error = CoreMessage::plain("The plugin's setting '" + settings[i].name + "' depends on itself, or on settings that depend on each other.");
				return false;
			}
			lpSetting = findSetting(settings, lpSetting->enabledBy);
		}
	}
	return true;
}

bool IsSettingEnabled(const std::vector<PluginSetting> &settings, size_t index, const std::map<std::string, std::string> &values)
{
	const PluginSetting *lpSetting = &settings[index];
	while (!lpSetting->enabledBy.empty())
	{
		const PluginSetting *lpOther = findSetting(settings, lpSetting->enabledBy);
		const std::map<std::string, std::string>::const_iterator given = values.find(lpOther->name);
		std::string value = given == values.end() ? lpOther->defaultValue : given->second;
		bool bYes = false;
		if (lpOther->type == PluginSetting::Bool && parseYesNo(value, bYes))
			value = bYes ? "1" : "0";
		if (std::find(lpSetting->enabledValues.begin(), lpSetting->enabledValues.end(), value) == lpSetting->enabledValues.end())
			return false;
		lpSetting = lpOther;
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

bool ParsePluginDescription(const std::string &text, uint32_t mpqdraftVersion, PluginDescription &description, CoreMessage &error)
{
	description = PluginDescription();
	error.clear();

	if (!IsValidUtf8(text))
	{
		error = CoreMessage::plain("The plugin's description isn't valid UTF-8 text.");
		return false;
	}

	// Notepad starts UTF-8 files with a byte order mark
	size_t position = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;

	// A plugin for a later MPQDraft can have what this one doesn't know, so that's what it's told,
	// whatever else it would find wrong
	const uint32_t needed = neededMPQDraftVersion(text, position);
	if (needed > mpqdraftVersion)
	{
		error = CoreMessage(CoreMessageCode::PluginNeedsNewerMPQDraft, {formatDate(needed)});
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
				error = CoreMessage::plain("The plugin's setting '" + setting.name + "' needs a name of at most " + std::to_string(PLUGIN_SETTING_NAME_MAX_LENGTH)
					+ " lower-case English letters, digits and '_', starting with a letter.");
				return false;
			}
			if (!settingNames.insert(setting.name).second)
			{
				error = CoreMessage::plain("The plugin declares the setting '" + setting.name + "' more than once.");
				return false;
			}
			if (description.settings.size() >= PLUGIN_MAX_SETTINGS)
			{
				error = CoreMessage::plain("The plugin has more than " + std::to_string(PLUGIN_MAX_SETTINGS) + " settings.");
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
			error = CoreMessage::plain("Line " + std::to_string(lineNumber) + " of the plugin's description has no '='.");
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
				error = CoreMessage::plain("The plugin's description gives '" + key + "' more than once.");
				return false;
			}
			if (bName && value.length() > PLUGIN_NAME_MAX_LENGTH)
			{
				error = CoreMessage::plain("The plugin's name in '" + key + "' is longer than " + std::to_string(PLUGIN_NAME_MAX_LENGTH) + " bytes.");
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
		else if (key != "games" && key != "mpqdraft")
			continue;  // Unknown fields are left for later versions of MPQDraft

		if (!seen.insert(key).second)
		{
			error = CoreMessage::plain("The plugin's description gives '" + key + "' more than once.");
			return false;
		}

		if (lpField)
			*lpField = value;
		else if (key == "games")
		{
			if (!splitGames(value, description.games))
			{
				error = CoreMessage::plain("The plugin's description has an empty name in 'games'.");
				return false;
			}
		}
		else if (!parseDate(value, description.minMPQDraftVersion))
		{
			error = CoreMessage::plain("The plugin's description gives 'mpqdraft' as '" + value + "', which isn't a date written as YYYYMMDD.");
			return false;
		}
	}

	if (section == SETTING && !checkSetting(description.settings.back(), seenInSetting, choiceLabels, error))
		return false;
	if (!checkDependencies(description.settings, error))
		return false;

	if (description.id.empty())
	{
		error = CoreMessage::plain("The plugin's description has no 'id'.");
		return false;
	}
	if (!isValidID(description.id))
	{
		error = CoreMessage::plain("The plugin's 'id' may only have lower-case English letters, digits, and '.', '-' and '_' after the first letter or digit, and be at most "
			+ std::to_string(PLUGIN_ID_MAX_LENGTH) + " long.");
		return false;
	}
	if (description.name.empty())
	{
		error = CoreMessage::plain("The plugin's description has no 'name'.");
		return false;
	}
	if (description.name.length() > PLUGIN_NAME_MAX_LENGTH)
	{
		error = CoreMessage::plain("The plugin's name is longer than " + std::to_string(PLUGIN_NAME_MAX_LENGTH) + " bytes.");
		return false;
	}
	if (description.minMPQDraftVersion > mpqdraftVersion)
	{
		error = CoreMessage(CoreMessageCode::PluginNeedsNewerMPQDraft, {formatDate(description.minMPQDraftVersion)});
		return false;
	}
	return true;
}

bool ReadPluginDescriptionText(const std::string &path, bool &found, std::string &text, CoreMessage &error)
{
	unsigned long systemError = 0;
	if (readLibraryResource(path, PLUGIN_DESCRIPTION_RESOURCE, 10, PLUGIN_DESCRIPTION_MAX_SIZE, found, text, systemError))  // RT_RCDATA
	{
		error.clear();
		return true;
	}
	error = CoreMessage::plain(systemError ? ansiToUtf8(describeSystemError(systemError, systemErrorText(systemError, path)))
		: "The plugin's description is larger than " + std::to_string(PLUGIN_DESCRIPTION_MAX_SIZE) + " bytes.");
	return false;
}

bool ReadPluginImage(const std::string &path, std::string &data)
{
	bool bFound = false;
	unsigned long systemError = 0;
	data.clear();
	if (readLibraryResource(path, PLUGIN_IMAGE_RESOURCE, 10, PLUGIN_IMAGE_MAX_SIZE, bFound, data, systemError))  // RT_RCDATA
		return bFound;
	data.clear();
	return systemError == 0;  // Too large
}
