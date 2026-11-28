/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginManagerDetail.h : What PluginManager's three files share. Only they
// include it. PluginManager.cpp has the list of plugins and their loading,
// PluginSelection.cpp the rules of what can be used together, and
// PluginManagerSettings.cpp the plugins' settings.

#ifndef PLUGINMANAGERDETAIL_H
#define PLUGINMANAGERDETAIL_H

#include <string>
#include "core/PluginManager.h"

namespace PluginManagerDetail
{
	// A path in the system code page, in UTF-8, for a message
	std::string utf8Path(const std::string &path);

	// Loads a plugin's DLL, if it isn't yet, and returns whether it's usable
	bool ensureLoaded(PluginInfo *info);

	// The number of a plugin's auxiliary modules, which loads it
	int getAuxiliaryModuleCount(PluginInfo *info);

	// Lower-case, in ASCII only
	std::string toLowerAscii(std::string text);
}

#endif // PLUGINMANAGERDETAIL_H
