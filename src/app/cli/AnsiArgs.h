/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// AnsiArgs.h - Converts command-line values for the patcher
//
// Arguments reach the parser as UTF-8, but the patcher, the SEMPQ creator,
// PluginManager, Storm and the games all use ANSI APIs, which take the system
// code page. These functions are used as parser transforms, so each one
// replaces the value and returns an error message, or an empty string if the
// value is fine.

#ifndef ANSIARGS_H
#define ANSIARGS_H

#include <string>

// Text that isn't a path, such as a name or registry key
std::string ansiText(std::string& value);

// A path used as written, apart from having backslashes. It may be relative
// to something other than the current directory.
std::string ansiRelativePath(std::string& value);

// A path relative to the current directory, made absolute, as the game runs
// from a different directory
std::string ansiFullPath(std::string& value);

// Same as ansiFullPath, for a file that must already exist
std::string ansiExistingFile(std::string& value);

// Same as ansiFullPath, for a folder that must already exist. It's looked for
// before the path is converted, as CLI11's own check would take the converted
// path for UTF-8.
std::string ansiExistingFolder(std::string& value);

#endif // ANSIARGS_H
