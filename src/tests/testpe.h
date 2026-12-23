/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testpe.h : Makes a Windows DLL that has only resources, for the tests, on
// any system. It's a valid 32-bit DLL without code, which Windows also loads
// to read its resources, so the tests can check that MPQDraft reads them as
// Windows does.

#ifndef TESTPE_H
#define TESTPE_H

#include <QByteArray>
#include <QList>
#include <QString>
#include <algorithm>
#include <map>
#include <vector>

struct TestResource
{
	// A type or a name: text, or else the number
	struct Id
	{
		Id(unsigned int number) : number(number) {}
		Id(const char *name) : name(QString::fromLatin1(name).toUpper()) {}

		unsigned int number = 0;
		QString name;

		// Named entries come first, by name, and then numbered ones, by number,
		// as Windows looks for them by halving the list
		bool operator<(const Id &other) const
		{
			if (name.isEmpty() != other.name.isEmpty())
				return !name.isEmpty();
			return name.isEmpty() ? number < other.number : name < other.name;
		}
	};

	Id type;
	Id name;
	QByteArray data;
	unsigned int language = 0;
};

namespace TestPE
{
	inline void put16(QByteArray &bytes, int offset, uint32_t value)
	{
		bytes[offset] = (char)(value & 0xFF);
		bytes[offset + 1] = (char)((value >> 8) & 0xFF);
	}

	inline void put32(QByteArray &bytes, int offset, uint32_t value)
	{
		put16(bytes, offset, value & 0xFFFF);
		put16(bytes, offset + 2, value >> 16);
	}

	inline int alignUp(int value, int alignment)
	{
		return (value + alignment - 1) / alignment * alignment;
	}

	// The resource section, at this address in the image
	inline QByteArray resourceSection(const QList<TestResource> &resources, uint32_t sectionRVA)
	{
		// Each resource by its index in the list
		typedef std::map<TestResource::Id, std::vector<int>> Names;
		std::map<TestResource::Id, Names> types;
		for (int i = 0; i < resources.size(); i++)
			types[resources[i].type][resources[i].name].push_back(i);

		// The directories, then the data entries, the names, and the data
		int size = 16 + 8 * (int)types.size();
		int nData = 0;
		for (const auto &type : types)
		{
			size += 16 + 8 * (int)type.second.size();
			for (const auto &name : type.second)
			{
				size += 16 + 8 * (int)name.second.size();
				nData += (int)name.second.size();
			}
		}
		const int dataEntries = size;
		size += 16 * nData;
		std::map<QString, int> stringOffsets;
		for (const auto &type : types)
		{
			if (!type.first.name.isEmpty() && !stringOffsets.count(type.first.name))
			{
				stringOffsets[type.first.name] = size;
				size += 2 + 2 * type.first.name.size();
			}
			for (const auto &name : type.second)
			{
				if (!name.first.name.isEmpty() && !stringOffsets.count(name.first.name))
				{
					stringOffsets[name.first.name] = size;
					size += 2 + 2 * name.first.name.size();
				}
			}
		}
		size = alignUp(size, 4);
		std::vector<int> dataOffsets;
		for (const TestResource &resource : resources)
		{
			dataOffsets.push_back(size);
			size = alignUp(size + resource.data.size(), 4);
		}

		QByteArray section(size, '\0');
		for (const auto &string : stringOffsets)
		{
			put16(section, string.second, string.first.size());
			for (int i = 0; i < string.first.size(); i++)
				put16(section, string.second + 2 + 2 * i, string.first.at(i).unicode());
		}
		auto writeDirectory = [&](int offset, const std::vector<TestResource::Id> &ids, const std::vector<uint32_t> &targets) {
			int nNamed = 0;
			for (const TestResource::Id &id : ids)
				nNamed += id.name.isEmpty() ? 0 : 1;
			put16(section, offset + 12, nNamed);
			put16(section, offset + 14, (uint32_t)ids.size() - nNamed);
			for (size_t i = 0; i < ids.size(); i++)
			{
				const int entry = offset + 16 + 8 * (int)i;
				put32(section, entry, ids[i].name.isEmpty() ? ids[i].number : 0x80000000u | (uint32_t)stringOffsets[ids[i].name]);
				put32(section, entry + 4, targets[i]);
			}
		};

		// Each level's directories one after another
		int nextDirectory = 16 + 8 * (int)types.size();
		int nextDataEntry = dataEntries;
		std::vector<TestResource::Id> typeIds;
		std::vector<uint32_t> typeTargets;
		std::vector<std::pair<int, const Names *>> typeDirectories;
		for (const auto &type : types)
		{
			typeIds.push_back(type.first);
			typeTargets.push_back(0x80000000u | (uint32_t)nextDirectory);
			typeDirectories.push_back({nextDirectory, &type.second});
			nextDirectory += 16 + 8 * (int)type.second.size();
		}
		writeDirectory(0, typeIds, typeTargets);
		for (const auto &typeDirectory : typeDirectories)
		{
			std::vector<TestResource::Id> nameIds;
			std::vector<uint32_t> nameTargets;
			std::vector<std::pair<int, std::vector<int>>> nameDirectories;
			for (const auto &name : *typeDirectory.second)
			{
				// Its languages by number, as Windows looks for them by halving the list
				std::vector<int> byLanguage = name.second;
				std::sort(byLanguage.begin(), byLanguage.end(), [&](int a, int b) { return resources[a].language < resources[b].language; });
				nameIds.push_back(name.first);
				nameTargets.push_back(0x80000000u | (uint32_t)nextDirectory);
				nameDirectories.push_back({nextDirectory, byLanguage});
				nextDirectory += 16 + 8 * (int)name.second.size();
			}
			writeDirectory(typeDirectory.first, nameIds, nameTargets);
			for (const auto &nameDirectory : nameDirectories)
			{
				std::vector<TestResource::Id> languages;
				std::vector<uint32_t> entries;
				for (int index : nameDirectory.second)
				{
					const TestResource &resource = resources[index];
					languages.push_back(TestResource::Id(resource.language));
					entries.push_back((uint32_t)nextDataEntry);
					put32(section, nextDataEntry, sectionRVA + (uint32_t)dataOffsets[index]);
					put32(section, nextDataEntry + 4, (uint32_t)resource.data.size());
					section.replace(dataOffsets[index], resource.data.size(), resource.data);
					nextDataEntry += 16;
				}
				writeDirectory(nameDirectory.first, languages, entries);
			}
		}
		return section;
	}
}

// A DLL with these resources and nothing else
inline QByteArray makeTestPE(const QList<TestResource> &resources)
{
	using namespace TestPE;
	const uint32_t sectionRVA = 0x1000;
	const QByteArray rsrc = resourceSection(resources, sectionRVA);
	const int rawSize = alignUp(rsrc.size(), 0x200);

	QByteArray pe(0x200 + rawSize, '\0');
	pe[0] = 'M';
	pe[1] = 'Z';
	put32(pe, 0x3C, 0x40);
	pe.replace(0x40, 4, QByteArray("PE\0\0", 4));

	// The file header
	const int file = 0x44;
	put16(pe, file, 0x14C);			// i386
	put16(pe, file + 2, 1);			// One section
	put16(pe, file + 16, 224);		// The optional header's size
	put16(pe, file + 18, 0x2102);	// An executable 32-bit DLL

	// The optional header
	const int optional = file + 20;
	put16(pe, optional, 0x10B);		// PE32
	put32(pe, optional + 8, rawSize);
	put32(pe, optional + 20, sectionRVA);
	put32(pe, optional + 24, sectionRVA);
	put32(pe, optional + 28, 0x10000000);	// The image base
	put32(pe, optional + 32, 0x1000);		// Section alignment
	put32(pe, optional + 36, 0x200);		// File alignment
	put16(pe, optional + 40, 4);
	put16(pe, optional + 48, 4);
	put32(pe, optional + 56, sectionRVA + alignUp(rsrc.size() ? rsrc.size() : 1, 0x1000));	// The image's size
	put32(pe, optional + 60, 0x200);		// The headers' size
	put16(pe, optional + 68, 2);			// For the GUI
	put32(pe, optional + 72, 0x100000);
	put32(pe, optional + 76, 0x1000);
	put32(pe, optional + 80, 0x100000);
	put32(pe, optional + 84, 0x1000);
	put32(pe, optional + 92, 16);			// Data directories
	put32(pe, optional + 96 + 8 * 2, sectionRVA);	// The resource directory
	put32(pe, optional + 96 + 8 * 2 + 4, rsrc.size());

	// The section
	const int section = optional + 224;
	pe.replace(section, 8, QByteArray(".rsrc\0\0\0", 8));
	put32(pe, section + 8, rsrc.size());
	put32(pe, section + 12, sectionRVA);
	put32(pe, section + 16, rawSize);
	put32(pe, section + 20, 0x200);
	put32(pe, section + 36, 0x40000040);	// Initialized data, readable

	pe.replace(0x200, rsrc.size(), rsrc);
	return pe;
}

// Version information, as a VERSIONINFO resource has it, with only the
// numbers, such as 1, 16, 1, 1
inline QByteArray makeTestVersionInfo(uint16_t a, uint16_t b, uint16_t c, uint16_t d)
{
	using namespace TestPE;
	QByteArray info(92, '\0');
	put16(info, 0, 92);	// Its length
	put16(info, 2, 52);	// VS_FIXEDFILEINFO's
	const char *key = "VS_VERSION_INFO";
	for (int i = 0; key[i]; i++)
		put16(info, 6 + 2 * i, (unsigned char)key[i]);
	put32(info, 40, 0xFEEF04BD);
	put32(info, 44, 0x00010000);
	put32(info, 48, ((uint32_t)a << 16) | b);
	put32(info, 52, ((uint32_t)c << 16) | d);
	put32(info, 56, ((uint32_t)a << 16) | b);
	put32(info, 60, ((uint32_t)c << 16) | d);
	put32(info, 64, 0x3F);
	put32(info, 76, 0x40004);	// VOS_NT_WINDOWS32
	put32(info, 80, 2);			// VFT_DLL
	return info;
}

// A program whose icon is a square of 32 by 32, all of one colour
inline QByteArray makeTestProgramWithIcon(uint8_t red, uint8_t green, uint8_t blue)
{
	const unsigned int ICON = 3, GROUP_ICON = 14;
	// Its group, which names the icon with ID 1, of 24 bits and 0xca8 bytes
	const QByteArray group = QByteArray::fromHex("000001000100" "20200000" "0100" "1800" "a80c0000" "0100");
	// Its header, its colours from the bottom row up, and a mask that hides none of them
	QByteArray icon = QByteArray::fromHex("28000000" "20000000" "40000000" "0100" "1800");
	icon.append(QByteArray(40 - icon.size(), '\0'));
	for (int i = 0; i < 32 * 32; i++)
		icon.append((char)blue).append((char)green).append((char)red);
	icon.append(QByteArray(32 * 4, '\0'));
	return makeTestPE({{ICON, 1, icon}, {GROUP_ICON, 1, group}});
}

#endif // TESTPE_H
