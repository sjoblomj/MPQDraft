/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginSettings.cpp : How new-style plugins' settings reach the game

#include "core/PluginSettings.h"

std::string FormatSettingValues(const std::vector<std::pair<std::string, std::string>> &values)
{
	std::string text;
	for (size_t i = 0; i < values.size(); i++)
		text += values[i].first + "=" + values[i].second + "\n";
	return text;
}

std::map<std::string, std::string> ParseSettingValues(const std::string &text)
{
	std::map<std::string, std::string> values;
	size_t position = 0;
	while (position < text.size())
	{
		size_t end = text.find('\n', position);
		if (end == std::string::npos)
			end = text.size();
		const std::string line = text.substr(position, end - position);
		position = end + 1;

		const size_t equals = line.find('=');
		if (equals != std::string::npos)
			values[line.substr(0, equals)] = line.substr(equals + 1);
	}
	return values;
}

bool OutputSettingHasFolder(const std::string &value)
{
	return value.find_first_of("\\/:") != std::string::npos;
}

// A full path: with a drive, as C:\ or C:, or from the root of one, as \folder or \\server
static bool IsFullOutputPath(const std::string &value)
{
	return (value.size() >= 2 && value[1] == ':') || (!value.empty() && (value[0] == '\\' || value[0] == '/'));
}

std::string ResolveOutputSetting(const std::string &value, const std::string &targetPath)
{
	const size_t slash = targetPath.find_last_of("\\/");
	if (value.empty() || IsFullOutputPath(value) || slash == std::string::npos)
		return value;
	return targetPath.substr(0, slash + 1) + value;
}
