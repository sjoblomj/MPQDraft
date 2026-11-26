/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginSettings.h : How new-style plugins' settings reach the game.
//
// MPQDraft passes them as modules of the plugin, so they take the same way to
// the game as the plugin's own files, including through SEMPQs:
//   - SETTINGS_VALUES_MODULE_ID: A UTF-8 text file with a "name=value" line
//     for each setting that isn't a file, in the order the plugin declares
//     them, as MPQDRAFTSETTING2 describes the values.
//   - settingFileModuleID(i): The file chosen for the plugin's i'th setting,
//     counting all settings, if it's a file setting with a file.
// In the game, MPQDraft reads the plugin's description to tell which settings
// are files. A setting that has neither gets its default.

#ifndef PLUGINSETTINGS_H
#define PLUGINSETTINGS_H

#include <stdint.h>
#include <map>
#include <string>
#include <vector>

#define SETTINGS_VALUES_MODULE_ID 0xFFFFFFFFu

inline uint32_t settingFileModuleID(uint32_t index)
{
	return 0xFFFF0000u + index;
}

// The values module's text, from settings that aren't files
std::string FormatSettingValues(const std::vector<std::pair<std::string, std::string>> &values);

// Reads the values module's text. Lines without a '=' are skipped.
std::map<std::string, std::string> ParseSettingValues(const std::string &text);

#endif // PLUGINSETTINGS_H
