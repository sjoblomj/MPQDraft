/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// CrashLog.h : The log written when the game crashes, with what happened, the
// registers, the call stack and the memory around them, for a plugin's author
// or MPQDraft's to look into. It's written from inside the crashed process, so
// nothing here trusts the registers or the memory they point to.

#ifndef CRASHLOG_H
#define CRASHLOG_H

#include <windows.h>
#include <string>

// Whether all of the memory can be read, without reading it
bool crashIsReadable(const void* lpAddress, size_t nSize);

// Where an address is, as "File.dll+0x1A2B" if it's in a module, else as "0x00401A2B"
std::string crashDescribeAddress(const void* lpAddress);

// The memory, 16 bytes to a line, in hex and as text, up to where it can't be read
std::string crashHexDump(const void* lpAddress, size_t nSize);

// The whole log, headed by what happened, such as "The game crashed"
std::string crashFormatLog(const EXCEPTION_RECORD& record, const CONTEXT& context, const std::string& what);

// Writes the log to a new file in the temporary folder, and returns its path, or an empty string if it couldn't be written
std::string crashWriteLog(const std::string& text);

#endif
