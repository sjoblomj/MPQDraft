/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PathText.h : The parts of a Windows path, found a character at a time in the
// code page the path is in, with CodePageText.h. In a double-byte code page the
// second byte of a letter can be a backslash, so a byte that looks like a
// separator may be half a letter. Each takes the code page, which is 0 for the
// system's, for a path from the A functions, and CODE_PAGE_UTF8 for one in
// UTF-8. Both '\\' and '/' separate folders, as Windows takes them.

#ifndef PATHTEXT_H
#define PATHTEXT_H

#include <stddef.h>
#include <string>

// Where the file name starts: after the last separator, or 0 if there's none
size_t fileNameStart(const std::string& path, unsigned int codePage);

// The file name, without its folder. Empty for a path ending in a separator.
std::string fileNameOf(const std::string& path, unsigned int codePage);

// The path with its file name swapped for another, in the same folder
std::string withFileName(const std::string& path, const std::string& fileName, unsigned int codePage);

// The folder and the name, with a backslash between them unless the folder
// already ends in a separator. Either may be empty, which gives the other.
std::string joinPath(const std::string& folder, const std::string& name, unsigned int codePage);

// The path without the separators it ends in, but for the one a root needs,
// such as "C:\" or "\"
std::string withoutTrailingSeparator(const std::string& path, unsigned int codePage);

// What's after the last dot in the file name, as it's written, or empty if
// there's no dot
std::string extensionOf(const std::string& path, unsigned int codePage);

// Whether the file name has a name and then this extension, given without its
// dot, in any case of its English letters
bool hasExtension(const std::string& path, const char* lpszExtension, unsigned int codePage);

#endif // PATHTEXT_H
