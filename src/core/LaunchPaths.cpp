/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// LaunchPaths.cpp : Builds the strings needed to start a patched game

#include <string.h>
#include "core/LaunchPaths.h"
#include "core/CodePageText.h"
#include "core/PatcherLimits.h"
#include "core/System.h"

std::string buildCommandLine(const std::string& targetPath, const std::string& parameters)
{
	return "\"" + targetPath + "\" " + parameters;
}

std::string parentDirectory(const std::string& path)
{
	// By character, as the second byte of a multi-byte character can be a backslash.
	// PathRemoveFileSpec does this too, but only accepts MAX_PATH characters.
	size_t length = findLastCharacterOf(path, "\\", 0);
	if (length == std::string::npos)
		return std::string();

	// Without its backslash, the root of a drive would mean the current folder on that drive
	if (length == 2 && path[1] == ':')
		length++;

	return path.substr(0, length);
}

bool isPathShortEnough(const std::string& path)
{
	return path.length() < MAX_PATH;
}

bool joinPath(const char* lpszDirectory, const char* lpszFileName, char* lpszOut, size_t outSize)
{
	if (strlen(lpszDirectory) >= MAX_PATH)
		return false;

	char szJoined[MAX_PATH + 1];
	strcpy(szJoined, lpszDirectory);

	if (lpszFileName && *lpszFileName)
	{
		// By character, as a folder can end in a letter whose second byte is a backslash
		if (szJoined[0] && !endsWithCharacterOf(szJoined, "\\", 0))
			strcat(szJoined, "\\");

		if (strlen(szJoined) + strlen(lpszFileName) >= MAX_PATH)
			return false;

		strcat(szJoined, lpszFileName);
	}

	if (strlen(szJoined) >= outSize)
		return false;

	strcpy(lpszOut, szJoined);
	return true;
}

bool hasExeExtension(const std::string& path, unsigned int codePage)
{
	const size_t separator = findLastCharacterOf(path, "\\/", codePage);
	const std::string fileName = separator == std::string::npos ? path : path.substr(separator + 1);

	const char* lpszExtension = ".exe";
	const size_t extensionLength = strlen(lpszExtension);
	if (fileName.length() <= extensionLength)
		return false;

	return equalsIgnoringCase(fileName.c_str() + fileName.length() - extensionLength, lpszExtension);
}

std::string pathFromFolder(const std::string& path, const std::string& folder, unsigned int codePage)
{
	if (!path.empty() && !isRelativePath(path))
		return path;

	// By character, as a folder can end in a letter whose second byte is a backslash
	std::string joined = folder;
	if (!path.empty())
	{
		if (!joined.empty() && !endsWithCharacterOf(joined, "\\/", codePage))
			joined += '\\';
		joined += path;
	}

	// Only one shorter than MAX_PATH is made canonical; a longer one is left as it is, and fails
	// later as too long
	std::string canonical;
	if (canonicalPath(joined, canonical))
		joined = canonical;
	if (joined.size() > 3 && endsWithCharacterOf(joined, "\\", codePage))
		joined.pop_back();
	return joined;
}
