/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// A SEMPQ's settings, as MPQDraft packs them into the stub and the stub unpacks them
#if !defined(SEMPQDATA_H)
#define SEMPQDATA_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// SEMPQs are fairly complicated. They consist of, in order, the SEMPQ executable stub, and Embedded File System (EFS), and the MPQ itself. Apart from the STUBDATA resource, the SEMPQ portion is invariant. The EFS contains all the plugins and plugin support files, as well as the MPQDraft DLL itself. The MPQ is just the MPQ used when creating the SEMPQ; originally, Storm would not load MPQs which were not at the very end of the disk file, but that restriction has since been removed to support the strong digital signature in Warcraft III.
//
// The STUBDATA resource is overwritten when the SEMPQ is made, with what
// packStubData gives. It has the layout 32-bit Windows gave the structure it
// once was, with every field 32 bits and little-endian, whatever the system:
//
//    0  a stamp: the time the SEMPQ was made, which isn't used
//    4  the size written, which is the fields and the strings
//    8  the SEMPQ's name, 32 bytes, ended within them
//   40  whether the SEMPQ has an MPQ
//   44  the target (STUB_TARGET_OFFSET), where the strings' offsets count from:
//       44 by the registry, 48 its key, 52 its value, 56 whether the value is
//       the program rather than its folder, 60 the target's folder, 64 the file
//       to patch, 68 the file to start, 72 the shunt count, 76 the parameters,
//       80 an icon, which isn't used, and 84 the flags for the patcher
//   88  the strings (STUB_HEADER_SIZE), each ended, in the order of their
//       fields. An empty one takes no room, and is the last string's end.
#define STUBDATASIZE 0x400
constexpr size_t STUB_TARGET_OFFSET = 44;
constexpr size_t STUB_HEADER_SIZE = 88;
constexpr size_t STUB_NAME_SIZE = 32;

// The room the stub has for the strings
#define SEMPQ_STRINGS_ROOM (STUBDATASIZE - STUB_HEADER_SIZE)

// The settings, in the system code page. For the meaning of each, see MPQStub.cpp.
struct StubSettings
{
	uint32_t stamp = 0;
	std::string name;	// At most STUB_NAME_SIZE - 1 bytes
	bool hasMPQ = false;	// If not, only plugins are loaded

	bool useRegistry = false;	// The program is found by the registry, or else by targetFolder
	std::string registryKey;
	std::string registryValue;
	bool valueIsFileName = false;	// The value is the program, rather than the folder it's in

	std::string targetFolder;
	std::string targetFileName;	// The program to patch; empty is the one started
	std::string spawnFileName;	// The program to start
	std::string parameters;
	uint32_t shuntCount = 0;
	uint32_t flags = 0;	// For the patcher
};

// How much of the room for strings the settings take
size_t stubTextSize(const StubSettings& settings);

// The settings as the stub reads them. False if they don't fit, or the name is too long.
bool packStubData(const StubSettings& settings, std::vector<unsigned char>& data);

// The settings from what packStubData wrote, of which size bytes are there. False
// if they're damaged, rather than reading outside them, or if their text is more
// than a stub has room for, as when several strings share theirs.
bool unpackStubData(const void* data, size_t size, StubSettings& settings);

#endif
