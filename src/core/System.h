/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// System.h : What core and the SEMPQ creator ask of the operating system,
// outside of the game. Everything else in them is plain C++, built and tested
// on any system (see docs/design.md).
//
// System_win.cpp does it with Windows. System_other.cpp is for building and
// testing elsewhere: files and folders work, and DLLs' resources and version
// information are read from their files (PEResources.h). What only Windows has
// (the registry, and running a DLL's code) is never found, so plugins' code
// isn't loaded and games aren't started, each saying so the way it would on
// Windows when something's missing.
//
// Paths are in the system code page, as Windows' A functions take them, unless
// a function says UTF-8.

#ifndef MPQDRAFT_SYSTEM_H
#define MPQDRAFT_SYSTEM_H

#include <stddef.h>
#include <string>
#include <vector>

// --- Files ----------------------------------------------------------------

// Whether there's a file, not a folder, at the path
bool fileExists(const std::string &path);
bool fileExistsUtf8(const std::string &path);

// Deletes the file. Returns false if it can't be.
bool deleteFile(const std::string &path);

// Whether the path is taken from the current folder, rather than from the root
// of a drive or a server
bool isRelativePath(const std::string &path);
bool isRelativePathUtf8(const std::string &path);

// The path with "." and ".." in it resolved. Returns false if it can't be.
// Only for paths shorter than MAX_PATH.
bool canonicalPath(const std::string &path, std::string &canonical);

// Whether there's a folder at the path, in UTF-8
bool folderExistsUtf8(const std::string &path);

// The full path of a path in UTF-8, from the current folder. On Windows, its
// forward slashes become backslashes. Returns false if it can't be made full.
bool makeFullPathUtf8(const std::string &path, std::string &fullPath);

// The same, or the path as it is if it can't be made full
std::string fullPathUtf8(const std::string &path);

// A new, empty file for temporary use, whose name starts with the prefix (at
// most three letters), or an empty string if it can't be made. On Windows, it's
// in the run's own folder (see GetTemporaryFolder), so it's deleted with it,
// also when the run was ended before it could delete it itself. There,
// QResourceInitialize has to have been called.
std::string createTemporaryFile(const char *lpszPrefix);

// --- The registry -----------------------------------------------------------

// The text values by this name under the key, in HKEY_CURRENT_USER and then
// HKEY_LOCAL_MACHINE, as far as each has one, in UTF-8. Values that aren't
// text are passed over. Never any without Windows.
std::vector<std::string> registryStrings(const std::string &key, const std::string &valueName);

// --- Programs and DLLs ----------------------------------------------------

// A program's version from its version information, such as "1.16.1.1", or an
// empty string if it has none
std::string getProgramVersion(const std::string &path);

// Whether a program, whose path is in UTF-8, has an icon of its own
bool programHasIconUtf8(const std::string &path);

// A DLL loaded into this process (an HMODULE on Windows), or NULL
typedef void *LibraryHandle;

// Loads a DLL, which runs its code. With besideItFirst, the DLLs it imports are
// looked for in its own folder first, as a plugin may come with some.
// Returns NULL if it can't be loaded, with error the system's code for why
// (see systemErrorText).
LibraryHandle loadLibrary(const std::string &path, bool besideItFirst, unsigned long &error);

// A function a DLL exports, to be cast to its own type with FunctionCast
// (common/FunctionCast.h)
typedef void (*LibraryFunction)();

// The function the DLL exports by this name, or NULL
LibraryFunction findLibraryFunction(LibraryHandle library, const char *lpszName);

void freeLibrary(LibraryHandle library);

// Reads a resource from a DLL or program without running any of its code. The
// resource is named by text, and its type by number. Returns false if the file
// can't be read, with error the system's code for why, or if the resource is
// larger than maxSize, with error 0. Otherwise found says whether it's there,
// and data receives it.
bool readLibraryResource(const std::string &path, const char *lpszName, unsigned int type,
	size_t maxSize, bool &found, std::string &data, unsigned long &error);

// --- Errors ---------------------------------------------------------------

// The system's own text for an error code, in the system code page, or an
// empty string if it has none. Windows' texts for some codes have a place for
// the file they're about, which is given the path, in the system code page.
std::string systemErrorText(unsigned long error, const std::string &path = std::string());

// --- The user ---------------------------------------------------------------

// The language Windows is shown in, as a language tag such as "en-US", or
// "en" if it can't be told
std::string systemLanguageTag();

// --- The debug log ----------------------------------------------------------
// See common/QDebug.h, which is where it's written on Windows. Without
// Windows, there's no log.

// The folder MPQDRAFT_DEBUG_LOG asks for the debug log to be written to, or an
// empty string for none
std::string debugLogFolder();

// Opens this program's debug log, if MPQDRAFT_DEBUG_LOG asks for one. Returns
// whether it did.
bool openDebugLog(const char *lpszProgramName);

// Writes a line to the debug log, if it's open
void writeDebugLog(const std::string &line);

void closeDebugLog();

#endif // MPQDRAFT_SYSTEM_H
