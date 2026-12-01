/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// LaunchPaths.h : Builds the strings needed to start a patched game, without
// any limit on the input that could overflow a buffer. All strings are in the
// system code page.

#ifndef LAUNCHPATHS_H
#define LAUNCHPATHS_H

#include <stddef.h>
#include <string>

// The command line for starting the target with these parameters
std::string buildCommandLine(const std::string& targetPath, const std::string& parameters);

// The folder that the file is in, in the code page given, or the system's for 0
std::string parentDirectory(const std::string& path, unsigned int codePage = 0);

// Whether the path fits the MAX_PATH buffers that the patcher and Windows' ANSI
// APIs use. This is measured in bytes, as that's what those buffers hold.
bool isPathShortEnough(const std::string& path);

// Writes the folder and file name, with a backslash between them, to the buffer.
// With no file name, it just copies the folder. Returns false, without writing
// anything, if the result doesn't fit in the buffer or isn't short enough to use
// as a path. Both are in the code page given, or the system's for 0.
bool joinPath(const char* lpszDirectory, const char* lpszFileName, char* lpszOut, size_t outSize, unsigned int codePage = 0);

// The path, if it's a full one, or else the path taken from the folder, as a
// SEMPQ's target is taken from the SEMPQ's own folder. ".." and "." are
// resolved. An empty path gives the folder. Both are in the code page given,
// or the system's for 0.
std::string pathFromFolder(const std::string& path, const std::string& folder, unsigned int codePage = 0);

// Whether the path's file name ends in ".exe", in any letter case, with a name
// before it, as Windows needs to run the file as a program. The path is in the
// code page given, or the system's for 0.
bool hasExeExtension(const std::string& path, unsigned int codePage = 0);

#endif // LAUNCHPATHS_H
