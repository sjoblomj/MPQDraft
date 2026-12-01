/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PathText.cpp : The parts of a Windows path, a character at a time

#include "core/PathText.h"
#include "core/CodePageText.h"

static const char* const SEPARATORS = "\\/";

size_t fileNameStart(const std::string& path, unsigned int codePage)
{
	const size_t separator = findLastCharacterOf(path, SEPARATORS, codePage);
	return separator == std::string::npos ? 0 : separator + 1;
}

std::string fileNameOf(const std::string& path, unsigned int codePage)
{
	return path.substr(fileNameStart(path, codePage));
}

std::string withFileName(const std::string& path, const std::string& fileName, unsigned int codePage)
{
	return path.substr(0, fileNameStart(path, codePage)) + fileName;
}

std::string joinPath(const std::string& folder, const std::string& name, unsigned int codePage)
{
	if (folder.empty())
		return name;
	if (name.empty())
		return folder;
	return endsWithCharacterOf(folder, SEPARATORS, codePage) ? folder + name : folder + "\\" + name;
}

// A drive's root, such as "C:\", or the current drive's, "\"
static bool isRoot(const std::string& path)
{
	return path.size() == 1 || (path.size() == 3 && path[1] == ':');
}

std::string withoutTrailingSeparator(const std::string& path, unsigned int codePage)
{
	std::string result = path;
	while (!isRoot(result) && endsWithCharacterOf(result, SEPARATORS, codePage))
		result.pop_back();
	return result;
}

std::string extensionOf(const std::string& path, unsigned int codePage)
{
	const std::string name = fileNameOf(path, codePage);
	const size_t dot = findLastCharacterOf(name, ".", codePage);
	return dot == std::string::npos ? std::string() : name.substr(dot + 1);
}

bool hasExtension(const std::string& path, const char* lpszExtension, unsigned int codePage)
{
	const std::string name = fileNameOf(path, codePage);
	const size_t dot = findLastCharacterOf(name, ".", codePage);
	if (dot == std::string::npos || dot == 0)
		return false;
	return equalsIgnoringCase(name.c_str() + dot + 1, lpszExtension, codePage);
}
