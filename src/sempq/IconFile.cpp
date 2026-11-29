/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// IconFile.cpp : A check that an .ico file is safe to read

#include "sempq/IconFile.h"
#include "core/TextEncoding.h"
#include <stdio.h>
#include <vector>

bool validateIconData(const uint8_t* lpData, uint32_t dwSize, std::string& errorMessage)
{
	if (dwSize < sizeof(ICONDIR))
	{
		errorMessage = "The file is too small";
		return false;
	}

	const ICONDIR* pIconDir = (const ICONDIR*)lpData;
	if (pIconDir->idReserved != 0 || pIconDir->idType != 1 || pIconDir->idCount == 0)
	{
		errorMessage = "The file doesn't have an icon header";
		return false;
	}

	// These can't overflow: a count of at most 65535 entries of 16 bytes fits in 32 bits
	const uint32_t dwEntriesSize = pIconDir->idCount * (uint32_t)sizeof(ICONDIRENTRY);
	if (dwEntriesSize > dwSize - sizeof(ICONDIR))
	{
		errorMessage = "The file is too small for the images it lists";
		return false;
	}

	const ICONDIRENTRY* pEntries = (const ICONDIRENTRY*)(lpData + sizeof(ICONDIR));
	for (uint32_t i = 0; i < pIconDir->idCount; i++)
	{
		// Subtracting from the size can't wrap around, as adding to the offset could
		if (pEntries[i].dwBytesInRes == 0 ||
			pEntries[i].dwImageOffset > dwSize ||
			pEntries[i].dwBytesInRes > dwSize - pEntries[i].dwImageOffset)
		{
			errorMessage = "An image in the file is outside the file";
			return false;
		}
	}

	return true;
}

bool validateIconFile(const std::string& path, std::string& errorMessage)
{
	// The path is in the system code page, and the message in UTF-8
	const std::string shownPath = ansiToUtf8(path);
	FILE* pFile = fopen(path.c_str(), "rb");
	if (!pFile)
	{
		errorMessage = "Unable to open icon file: " + shownPath;
		return false;
	}

	// Read to the end, as an icon is small, but no further than one can be, as the wizard checks the file as its path is typed
	std::vector<uint8_t> data;
	uint8_t buffer[4096];
	size_t nRead;
	while (data.size() <= MAX_ICON_FILE_SIZE && (nRead = fread(buffer, 1, sizeof(buffer), pFile)) > 0)
		data.insert(data.end(), buffer, buffer + nRead);
	const bool bRead = !ferror(pFile);
	fclose(pFile);

	if (!bRead)
	{
		errorMessage = "Unable to read icon file: " + shownPath;
		return false;
	}
	if (data.size() > MAX_ICON_FILE_SIZE)
	{
		errorMessage = "Invalid icon file: " + shownPath + ". The file is too large for an icon.";
		return false;
	}
	const uint32_t dwSize = (uint32_t)data.size();

	std::string reason;
	if (!validateIconData(data.data(), dwSize, reason))
	{
		errorMessage = "Invalid icon file: " + shownPath + ". " + reason + ".";
		return false;
	}

	return true;
}
