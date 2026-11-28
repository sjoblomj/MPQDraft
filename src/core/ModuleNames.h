/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// ModuleNames.h : The file names of plugins' modules in SEMPQs.
//
// SEMPQs store each module by its plugin's component ID and its module ID,
// without a name. The names go in an entry of their own, so that the stub can
// unpack each plugin's modules into a folder of its own under their names: a
// plugin's DLL then finds DLLs of its own beside it, and files keep their
// extensions. Its text has a line for each module: the component ID and the
// module ID in hexadecimal, and the file name, separated by spaces, in the
// system code page. A SEMPQ comes from someone else, so the stub only uses
// names that can't lead out of the plugin's folder.

#ifndef MODULENAMES_H
#define MODULENAMES_H

#include <stdint.h>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

// A module, by its plugin's component ID and its module ID
typedef std::pair<uint32_t, uint32_t> ModuleKey;

struct NamedModule
{
	ModuleKey key;
	std::string path;  // The module's file, of which only the name is kept
};

// The names entry's text. The paths are in the code page given, or the
// system's for 0, as are the names in the next two.
std::string FormatModuleNames(const std::vector<NamedModule> &modules, unsigned int codePage = 0);

// Reads the names entry's text. Lines that aren't valid, or give a name that
// isn't safe, are skipped, so those modules get no name.
std::map<ModuleKey, std::string> ParseModuleNames(const std::string &text, unsigned int codePage = 0);

// Whether a name is only a file name, so it can't lead out of a folder: not
// empty, not "." or "..", without '\\', '/' or ':', without characters below
// 32 or any of <>"|?*, not ending in a space or a dot, and short enough. A
// double-byte letter whose second byte is one of those is a letter.
bool IsSafeModuleName(const std::string &name, unsigned int codePage = 0);

// Where a module is unpacked, under the folder for the SEMPQ's modules: in a
// folder for its plugin, named by the component ID, under its own name. A
// name already used there, in any case, puts it in a subfolder named by its
// module ID instead. usedPaths holds the paths given so far, in lower case.
std::string ModuleUnpackPath(const std::string &baseFolder, ModuleKey key, const std::string &name,
                             std::set<std::string> &usedPaths);

#endif // MODULENAMES_H
