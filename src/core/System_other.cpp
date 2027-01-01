/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// System_other.cpp : System.h for systems other than Windows, for building and
// testing MPQDraft's code there. Files work, with the standard library, and
// DLLs' resources and programs' versions are read from their files
// (PEResources.h). There is no registry, and no Windows DLL can be loaded, so
// plugins' code and the patcher fail as a missing file would on Windows.

#include "core/System.h"
#include "core/PEResources.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <system_error>
#include <filesystem>
#include <unistd.h>

namespace fs = std::filesystem;

// --- Files ----------------------------------------------------------------

bool fileExists(const std::string &path)
{
	std::error_code error;
	return fs::is_regular_file(fs::path(path), error);
}

bool fileExistsUtf8(const std::string &path)
{
	return fileExists(path);
}

bool deleteFile(const std::string &path)
{
	std::error_code error;
	return fs::remove(fs::path(path), error);
}

bool isRelativePath(const std::string &path)
{
	return fs::path(path).is_relative();
}

bool isRelativePathUtf8(const std::string &path)
{
	return isRelativePath(path);
}

bool canonicalPath(const std::string &path, std::string &canonical)
{
	if (path.empty())
		return false;
	std::string normal = fs::path(path).lexically_normal().string();
	// Without the separator at the end that a folder gets, as Windows' PathCanonicalize leaves it
	if (normal.size() > 1 && normal.back() == '/' && path.back() != '/')
		normal.pop_back();
	canonical = normal;
	return true;
}

bool folderExistsUtf8(const std::string &path)
{
	std::error_code error;
	return fs::is_directory(fs::path(path), error);
}

bool makeFullPathUtf8(const std::string &path, std::string &fullPath)
{
	if (path.empty())
		return false;
	std::error_code error;
	const fs::path full = fs::absolute(fs::path(path), error);
	if (error)
		return false;
	fullPath = full.lexically_normal().string();
	return true;
}

std::string fullPathUtf8(const std::string &path)
{
	std::string fullPath;
	return makeFullPathUtf8(path, fullPath) ? fullPath : path;
}

std::string createTemporaryFile(const char *lpszPrefix)
{
	std::error_code error;
	const fs::path folder = fs::temp_directory_path(error);
	if (error)
		return std::string();
	std::string pattern = (folder / (std::string(lpszPrefix) + "XXXXXX")).string();
	const int file = mkstemp(&pattern[0]);
	if (file < 0)
		return std::string();
	close(file);
	return pattern;
}

// --- The registry -----------------------------------------------------------

std::vector<std::string> registryStrings(const std::string &, const std::string &)
{
	return std::vector<std::string>();
}

// --- Programs and DLLs ----------------------------------------------------

// ERROR_FILE_NOT_FOUND and ERROR_BAD_FORMAT, as Windows numbers them
static const unsigned long NOT_FOUND = 2, BAD_FORMAT = 11;

std::string getProgramVersion(const std::string &path)
{
	return readPEVersion(path);
}

bool programHasIconUtf8(const std::string &path)
{
	return hasPEResourceOfType(path, 14);  // RT_GROUP_ICON
}

LibraryHandle loadLibrary(const std::string &, bool, unsigned long &error)
{
	error = NOT_FOUND;
	return NULL;
}

LibraryFunction findLibraryFunction(LibraryHandle, const char *)
{
	return NULL;
}

void freeLibrary(LibraryHandle)
{
}

bool readLibraryResource(const std::string &path, const char *lpszName, unsigned int type,
	size_t maxSize, bool &found, std::string &data, unsigned long &error)
{
	error = 0;
	if (readPEResource(path, type, lpszName, maxSize, found, data))
		return true;
	// It doesn't say why it failed, but one that's too large can be found
	bool isThere = false;
	PEResourceLocation location;
	if (!findPEResource(path, type, lpszName, isThere, location) || !isThere || location.size <= maxSize)
		error = BAD_FORMAT;
	return false;
}

// --- Errors ---------------------------------------------------------------

std::string systemErrorText(unsigned long error, const std::string &)
{
	if (error == NOT_FOUND)
		return "Windows DLLs can only be loaded on Windows.";
	if (error == BAD_FORMAT)
		return "The file isn't a Windows DLL that can be read.";
	return std::string();
}

// --- The user ---------------------------------------------------------------

std::string systemLanguageTag()
{
	// Such as "sv_SE.UTF-8", from the usual variables
	for (const char *lpszVariable : {"LC_ALL", "LC_MESSAGES", "LANG"})
	{
		const char *lpszValue = getenv(lpszVariable);
		if (!lpszValue || !*lpszValue)
			continue;
		std::string tag(lpszValue, strcspn(lpszValue, ".@"));
		for (char &c : tag)
		{
			if (c == '_')
				c = '-';
		}
		if (tag.empty() || tag == "C" || tag == "POSIX")
			break;
		return tag;
	}
	return "en";
}

// --- The debug log ----------------------------------------------------------

std::string debugLogFolder()
{
	return std::string();
}

bool openDebugLog(const char *)
{
	return false;
}

void writeDebugLog(const std::string &)
{
}

void closeDebugLog()
{
}
