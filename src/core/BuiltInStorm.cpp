/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "core/BuiltInStorm.h"
#include <stdio.h>

// Far larger than any of the games' programs. Nothing is said of a larger one, rather than reading only part of it.
static const long MAX_PROGRAM_SIZE = 64 * 1024 * 1024;

// The file in lower case, as the names of DLLs are written in any. Empty if it can't be read.
static std::string readInLowerCase(const std::string& path)
{
	std::string contents;
	FILE* pFile = fopen(path.c_str(), "rb");
	if (!pFile)
		return contents;

	long size = -1;
	if (fseek(pFile, 0, SEEK_END) == 0)
		size = ftell(pFile);
	if (size > 0 && size <= MAX_PROGRAM_SIZE && fseek(pFile, 0, SEEK_SET) == 0)
	{
		contents.resize((size_t)size);
		if (fread(&contents[0], 1, contents.size(), pFile) != contents.size())
			contents.clear();
	}
	fclose(pFile);

	for (char& c : contents)
	{
		if (c >= 'A' && c <= 'Z')
			c += 'a' - 'A';
	}
	return contents;
}

bool hasBuiltInStorm(const std::string& programPath)
{
	const std::string program = readInLowerCase(programPath);
	auto has = [&](const char* lpszText) { return program.find(lpszText) != std::string::npos; };

	// Two texts from Storm's own code. Some programs that use the DLL have one of them, as StarEdit and Warcraft II BNE do.
	if (!has("blizzard_storm") || !has("source\\sfile.cpp"))
		return false;

	// The names the patcher knows Storm by
	return !has("storm.dll") && !has("stormae.dll") && !has("stormbe.dll");
}
