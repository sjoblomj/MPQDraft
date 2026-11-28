/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// IconFile.h : The layout of .ico files, and a check that one is safe to read

#ifndef ICONFILE_H
#define ICONFILE_H

#include <windows.h>
#include <string>

#pragma pack(push, 1)
struct ICONDIR
{
	WORD idReserved;
	WORD idType;
	WORD idCount;
};

struct ICONDIRENTRY
{
	BYTE bWidth;
	BYTE bHeight;
	BYTE bColorCount;
	BYTE bReserved;
	WORD wPlanes;
	WORD wBitCount;
	DWORD dwBytesInRes;
	DWORD dwImageOffset;
};
#pragma pack(pop)

// Whether everything the header promises is inside the data. On failure, gives
// the reason in errorMessage.
bool validateIconData(const BYTE* lpData, DWORD dwSize, std::string& errorMessage);

// Reads the file, whose path is in the system code page, and validates it. On
// failure, gives the reason in errorMessage, in UTF-8.
bool validateIconFile(const std::string& path, std::string& errorMessage);

#endif // ICONFILE_H
