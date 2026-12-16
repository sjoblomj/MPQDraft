/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PEResources.h : Reads the resources of a Windows program or DLL from its
// file, on any system: the portable executable (PE) format's headers, its
// sections and its resource directory. Nothing in the file is run.
//
// Windows does this itself with LoadLibraryEx and FindResource, which
// System_win.cpp uses, so on Windows it's exactly what Windows does, apart
// from isWholeProgram, which Windows doesn't check. The rest is for
// System_other.cpp, so plugins' descriptions, programs' versions and SEMPQs
// can be read elsewhere too. The tests check that the two agree.

#ifndef PERESOURCES_H
#define PERESOURCES_H

#include <stddef.h>
#include <stdint.h>
#include <string>

// A resource's type or name: a number, such as 10 for RT_RCDATA, or text,
// which is compared as FindResource compares it, whatever the case of its
// English letters. Text such as "#10" is the number, as FindResource has it.
struct PEResourceId
{
	PEResourceId(unsigned int number) : number(number) {}
	PEResourceId(const char *lpszName);

	unsigned int number = 0;
	std::string name;	// When it isn't a number
};

// Where a resource's data is in the file
struct PEResourceLocation
{
	uint32_t fileOffset = 0;
	uint32_t size = 0;
};

// Whether the file is a program or DLL that has all of its sections, and so
// wasn't cut off within them. LoadLibraryEx takes one that was when it's only
// loaded as data, and its resources are then read past the end of the file.
bool isWholeProgram(const std::string &path);

// Finds the resource in the file, whose path is in the system code page. Of
// several languages, the neutral one is taken, or else the lowest-numbered.
// Windows would prefer the user's language, but MPQDraft's resources only
// ever have one. Returns false if the file can't be read as a program or DLL.
// Otherwise found says whether it has the resource, and where it is.
bool findPEResource(const std::string &path, const PEResourceId &type, const PEResourceId &name,
	bool &found, PEResourceLocation &location);

// Reads the resource, as findPEResource finds it. Also returns false if it's
// larger than maxSize.
bool readPEResource(const std::string &path, const PEResourceId &type, const PEResourceId &name,
	size_t maxSize, bool &found, std::string &data);

// Whether the file is a program or DLL with any resource of this type
bool hasPEResourceOfType(const std::string &path, const PEResourceId &type);

// The version a program's or DLL's version information gives, such as
// "1.16.1.1", or an empty string if it has none, as getProgramVersion has it
std::string readPEVersion(const std::string &path);

#endif // PERESOURCES_H
