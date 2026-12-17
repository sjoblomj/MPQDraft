/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginDescription.h : Reads a new-style plugin's description, which says what
// the plugin is without running any of its code. The format is described under
// PLUGIN DESCRIPTION in MPQDraftPlugin.h.

#ifndef PLUGINDESCRIPTION_H
#define PLUGINDESCRIPTION_H

#include "core/CoreMessage.h"
#include <stdint.h>
#include <map>
#include <string>
#include <vector>

// The name of the resource in a plugin's DLL that holds its description
#define PLUGIN_DESCRIPTION_RESOURCE "MPQDRAFT_PLUGIN"

// The name of the resource that holds the image shown above its settings
#define PLUGIN_IMAGE_RESOURCE "MPQDRAFT_PLUGIN_IMAGE"

// The most that image may hold, in bytes
#define PLUGIN_IMAGE_MAX_SIZE (1024 * 1024)

// The most a description may hold, in bytes
#define PLUGIN_DESCRIPTION_MAX_SIZE 65536

// The longest name a plugin may have, in bytes of UTF-8
#define PLUGIN_NAME_MAX_LENGTH 255

// The longest ID a plugin may have
#define PLUGIN_ID_MAX_LENGTH 64

// The longest name a setting, or one of a choice setting's choices, may have
#define PLUGIN_SETTING_NAME_MAX_LENGTH 64

// The most settings a plugin may have
#define PLUGIN_MAX_SETTINGS 32

// A text in other languages, by language tag in lower case, such as "sv" or
// "zh-cn". See LocalizePluginDescription.
typedef std::map<std::string, std::string> PluginTranslations;

struct PluginSettingChoice
{
	std::string value;  // What the plugin is given, a name like a setting's
	std::string label;
	PluginTranslations labels;
};

// A setting a plugin declares in its description, which MPQDraft shows the user
struct PluginSetting
{
	enum Type { File, Text, Bool, Choice, Output };

	std::string name;           // Lower-case letters, digits and '_', starting with a letter
	Type type = Text;
	std::string label;
	std::string description;    // Shown to the user, may be empty
	bool required = false;      // Never for Bool
	std::string defaultValue;   // "1" or "0" for Bool, which always has one. Empty if none, and always for File.
	std::vector<PluginSettingChoice> choices;  // For Choice, in order
	std::vector<std::string> extensions;       // For File and Output, such as "mpq". Empty for any file.
	std::string enabledBy;      // The Bool or Choice setting this one depends on, or empty
	std::vector<std::string> enabledValues;    // The values of that one this one can be used with, "1" or "0" for Bool
	PluginTranslations labels, descriptions;
};

struct PluginDescription
{
	std::string id;           // Such as "com.example.stargraft"
	std::string name;
	std::string version;      // Free-form, such as "1.2.0". May be empty.
	std::string author;       // May be empty
	std::string description;  // May be empty
	std::vector<std::string> games;  // The games the plugin is for, or empty for any
	uint32_t minMPQDraftVersion = 0; // The oldest MPQDraft it works with, as YYYYMMDD, or 0
	std::vector<PluginSetting> settings;  // In the order they're declared
	PluginTranslations names, descriptions;
};

/*
	ParsePluginDescription
	Reads a description from its text, in UTF-8. Returns false if the text
	isn't a valid description, or the plugin needs a version of MPQDraft newer
	than mpqdraftVersion, with the reason in error. Mistakes in the text are
	for the plugin's author, and only in English.
*/
bool ParsePluginDescription(const std::string &text, uint32_t mpqdraftVersion, PluginDescription &description, CoreMessage &error);

/*
	IsSettingEnabled
	Whether the user can give a setting a value: the setting it depends on, if
	any, has one of the values it names, and is enabled itself. values are by
	name, with a Bool as "1" and "0" or "yes" and "no", and a setting without
	one has its default. The settings are those of a description that was read.
*/
bool IsSettingEnabled(const std::vector<PluginSetting> &settings, size_t index, const std::map<std::string, std::string> &values);

/*
	LocalizePluginDescription
	The description with the texts shown to the user in a language, given as a
	language tag such as "sv" or "zh-CN", where the plugin has them in it:
	its name and description, and its settings' labels, descriptions and
	choices. A text is taken from the translation for the whole tag, or else
	for the part before the first '-', or else left as it is. Letter case
	doesn't matter. Everything else is the same in every language.
*/
PluginDescription LocalizePluginDescription(const PluginDescription &description, const std::string &language);

// Whether text is valid UTF-8, without overlong forms or surrogates
bool IsValidUtf8(const std::string &text);

/*
	ReadPluginDescriptionText
	Reads the description resource from a plugin's DLL, without running any of
	the plugin's code. The path is in the system code page. Returns false if
	the DLL can't be read, or its description is larger than
	PLUGIN_DESCRIPTION_MAX_SIZE, with error saying which. Otherwise
	found says whether it has one, and text receives it.
*/
bool ReadPluginDescriptionText(const std::string &path, bool &found, std::string &text, CoreMessage &error);

/*
	ReadPluginImage
	Reads the image resource from a plugin's DLL, without running any of the
	plugin's code. The path is in the system code page. Returns whether it has
	one. data receives it as it's in the DLL, which needn't be a valid image,
	or nothing if it's larger than PLUGIN_IMAGE_MAX_SIZE.
*/
bool ReadPluginImage(const std::string &path, std::string &data);

#endif // PLUGINDESCRIPTION_H
