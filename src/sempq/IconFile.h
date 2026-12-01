/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// IconFile.h : The layout of .ico files, and a check that one is safe to read

#ifndef ICONFILE_H
#define ICONFILE_H

#include <stdint.h>
#include <string>
#include <vector>
#include "core/CoreMessage.h"

#pragma pack(push, 1)
struct ICONDIR
{
	uint16_t idReserved;
	uint16_t idType;
	uint16_t idCount;
};

struct ICONDIRENTRY
{
	uint8_t bWidth;
	uint8_t bHeight;
	uint8_t bColorCount;
	uint8_t bReserved;
	uint16_t wPlanes;
	uint16_t wBitCount;
	uint32_t dwBytesInRes;
	uint32_t dwImageOffset;
};

// An image in an icon of a program's resources (RT_GROUP_ICON), which is
// another resource, of its own number, rather than in the same file
struct GRPICONDIRENTRY
{
	uint8_t bWidth;
	uint8_t bHeight;
	uint8_t bColorCount;
	uint8_t bReserved;
	uint16_t wPlanes;
	uint16_t wBitCount;
	uint32_t dwBytesInRes;
	uint16_t nId;
};
#pragma pack(pop)

// The largest icon file MPQDraft takes. Icons with every size Windows uses are
// well under it.
static const uint32_t MAX_ICON_FILE_SIZE = 8 * 1024 * 1024;

// Whether everything the header promises is inside the data. On failure, gives
// the reason in errorMessage.
bool validateIconData(const uint8_t* lpData, uint32_t dwSize, std::string& errorMessage);

// Reads the file, whose path is in the system code page, into data, and
// validates it. On failure, data is empty, and error says why.
bool readIconFile(const std::string& path, std::vector<uint8_t>& data, CoreMessage& error);

// readIconFile, with the reason in English, in UTF-8
bool validateIconFile(const std::string& path, std::string& errorMessage);

// The icon, as a program's resources have it (RT_GROUP_ICON), for an icon
// file's data, which has been validated: the same header, and an entry for each
// image, which is numbered from 1 in the order the file has them
std::vector<uint8_t> iconGroupFor(const uint8_t* lpIconData);

#endif // ICONFILE_H
