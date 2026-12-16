/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PEResources.cpp : Reading resources from a PE file. Every number in the file
// is little-endian, and every offset is checked against what was read before
// it's followed, as the file may be broken or made to mislead.

#include "core/PEResources.h"
#include <stdio.h>
#include <stdlib.h>
#include <utility>
#include <vector>

PEResourceId::PEResourceId(const char *lpszName)
{
	if (lpszName && lpszName[0] == '#')
		number = (unsigned int)strtoul(lpszName + 1, NULL, 10);
	else
		name = lpszName ? lpszName : "";
}

// The resource directory is read whole; no program's is near this large
static const uint32_t MAX_RESOURCE_SECTION = 64 * 1024 * 1024;
static const uint32_t MAX_SECTIONS = 96;
static const uint32_t RESOURCE_DIRECTORY_ENTRY = 2;

static uint16_t read16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t read32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

namespace
{
	class PEFile
	{
	public:
		explicit PEFile(const std::string &path) : m_pFile(fopen(path.c_str(), "rb")) {}
		~PEFile() { if (m_pFile) fclose(m_pFile); }
		PEFile(const PEFile &) = delete;
		PEFile &operator=(const PEFile &) = delete;

		// Reads exactly size bytes at the offset
		bool read(uint32_t offset, uint32_t size, std::vector<uint8_t> &data)
		{
			data.resize(size);
			return m_pFile && fseek(m_pFile, (long)offset, SEEK_SET) == 0
				&& (size == 0 || fread(data.data(), 1, size, m_pFile) == size);
		}

		// Reads the headers, and where the resource directory is. Returns false if
		// the file isn't a PE file.
		bool open()
		{
			std::vector<uint8_t> dos;
			if (!read(0, 64, dos) || dos[0] != 'M' || dos[1] != 'Z')
				return false;
			const uint32_t peOffset = read32(&dos[60]);

			// The signature and the file header, then the optional header
			std::vector<uint8_t> header;
			if (peOffset > 0x10000000 || !read(peOffset, 24, header) || read32(&header[0]) != 0x00004550)  // "PE\0\0"
				return false;
			const uint32_t nSections = read16(&header[6]);
			const uint32_t optionalSize = read16(&header[20]);
			if (nSections > MAX_SECTIONS)
				return false;

			std::vector<uint8_t> optional;
			if (!read(peOffset + 24, optionalSize, optional) || optionalSize < 2)
				return false;
			const uint16_t magic = read16(&optional[0]);
			// Where the data directories start, after the fields PE32 and PE32+ lay out differently
			const uint32_t directories = magic == 0x10b ? 96 : magic == 0x20b ? 112 : 0;
			if (!directories || optionalSize < directories)
				return false;
			const uint32_t nDirectories = read32(&optional[directories - 4]);
			if (nDirectories > RESOURCE_DIRECTORY_ENTRY && optionalSize >= directories + 8 * (RESOURCE_DIRECTORY_ENTRY + 1))
			{
				m_resourceRVA = read32(&optional[directories + 8 * RESOURCE_DIRECTORY_ENTRY]);
				m_resourceSize = read32(&optional[directories + 8 * RESOURCE_DIRECTORY_ENTRY + 4]);
			}

			std::vector<uint8_t> sections;
			if (!read(peOffset + 24 + optionalSize, nSections * 40, sections))
				return false;
			const uint64_t fileSize = size();
			for (uint32_t i = 0; i < nSections; i++)
			{
				const uint8_t *p = &sections[i * 40];
				Section section;
				section.virtualSize = read32(p + 8);
				section.virtualAddress = read32(p + 12);
				section.rawSize = read32(p + 16);
				section.rawOffset = read32(p + 20);
				// A program that was cut off has a section that goes past the end of
				// its file. Windows doesn't run one, though it may load it as data.
				if (section.rawSize && (uint64_t)section.rawOffset + section.rawSize > fileSize)
					return false;
				m_sections.push_back(section);
			}
			return true;
		}

		// The file's size in bytes, or as large as can be if it can't be told,
		// as where a long is 32 bits for a file of 2 GB or more
		uint64_t size()
		{
			if (!m_pFile || fseek(m_pFile, 0, SEEK_END) != 0)
				return UINT64_MAX;
			const long size = ftell(m_pFile);
			return size < 0 ? UINT64_MAX : (uint64_t)size;
		}

		// The file offset of an address in the loaded image, if the file has it
		bool fileOffsetOf(uint32_t rva, uint32_t size, uint32_t &offset) const
		{
			for (const Section &section : m_sections)
			{
				if (rva < section.virtualAddress)
					continue;
				const uint32_t within = rva - section.virtualAddress;
				if (within >= section.rawSize || size > section.rawSize - within)
					continue;
				offset = section.rawOffset + within;
				return true;
			}
			return false;
		}

		uint32_t resourceRVA() const { return m_resourceRVA; }
		uint32_t resourceSize() const { return m_resourceSize; }

	private:
		struct Section
		{
			uint32_t virtualSize = 0, virtualAddress = 0, rawSize = 0, rawOffset = 0;
		};

		FILE *m_pFile;
		std::vector<Section> m_sections;
		uint32_t m_resourceRVA = 0, m_resourceSize = 0;
	};

	// The resource directory, read whole
	class ResourceDirectory
	{
	public:
		explicit ResourceDirectory(std::vector<uint8_t> data) : m_data(std::move(data)) {}

		// The entry for the id in the directory at the offset: where it leads, and
		// whether that's another directory. Returns false if there's none.
		bool find(uint32_t directory, const PEResourceId &id, uint32_t &target, bool &isDirectory) const
		{
			uint32_t nNamed, nNumbered;
			if (!counts(directory, nNamed, nNumbered))
				return false;
			for (uint32_t i = 0; i < nNamed + nNumbered; i++)
			{
				const uint8_t *entry = &m_data[directory + 16 + i * 8];
				const uint32_t nameField = read32(entry);
				const bool bNamed = (nameField & 0x80000000) != 0;
				if (bNamed ? !id.name.empty() && nameMatches(nameField & 0x7FFFFFFF, id.name)
					: id.name.empty() && nameField == id.number)
				{
					const uint32_t targetField = read32(entry + 4);
					target = targetField & 0x7FFFFFFF;
					isDirectory = (targetField & 0x80000000) != 0;
					return true;
				}
			}
			return false;
		}

		// The language: the neutral one, or else the first
		bool findLanguage(uint32_t directory, uint32_t &target) const
		{
			bool isDirectory;
			if (find(directory, PEResourceId(0u), target, isDirectory))
				return !isDirectory;
			uint32_t nNamed, nNumbered;
			if (!counts(directory, nNamed, nNumbered) || nNamed + nNumbered == 0)
				return false;
			const uint32_t targetField = read32(&m_data[directory + 16 + 4]);
			target = targetField & 0x7FFFFFFF;
			return (targetField & 0x80000000) == 0;
		}

		// Whether the directory at the offset has no entries, or isn't a whole one
		bool isEmpty(uint32_t directory) const
		{
			uint32_t nNamed, nNumbered;
			return !counts(directory, nNamed, nNumbered) || nNamed + nNumbered == 0;
		}

		// A data entry: where the data is, as an address in the image, and its size
		bool dataEntry(uint32_t offset, uint32_t &rva, uint32_t &size) const
		{
			if (offset > m_data.size() || m_data.size() - offset < 16)
				return false;
			rva = read32(&m_data[offset]);
			size = read32(&m_data[offset + 4]);
			return true;
		}

	private:
		bool counts(uint32_t directory, uint32_t &nNamed, uint32_t &nNumbered) const
		{
			if (directory > m_data.size() || m_data.size() - directory < 16)
				return false;
			nNamed = read16(&m_data[directory + 12]);
			nNumbered = read16(&m_data[directory + 14]);
			return (m_data.size() - directory - 16) / 8 >= nNamed + nNumbered;
		}

		// Names are counted UTF-16, compared whatever the case of English letters
		bool nameMatches(uint32_t offset, const std::string &name) const
		{
			if (offset > m_data.size() || m_data.size() - offset < 2)
				return false;
			const uint32_t length = read16(&m_data[offset]);
			if ((m_data.size() - offset - 2) / 2 < length || length != name.size())
				return false;
			for (uint32_t i = 0; i < length; i++)
			{
				uint32_t stored = read16(&m_data[offset + 2 + i * 2]);
				uint32_t wanted = (unsigned char)name[i];
				if (stored >= 'a' && stored <= 'z')
					stored -= 'a' - 'A';
				if (wanted >= 'a' && wanted <= 'z')
					wanted -= 'a' - 'A';
				if (stored != wanted)
					return false;
			}
			return true;
		}

		std::vector<uint8_t> m_data;
	};
}

bool isWholeProgram(const std::string &path)
{
	return PEFile(path).open();
}

// Reads the file's resource directory, which is empty if it has none. Returns false if it can't be.
static bool readResourceDirectory(PEFile &file, std::vector<uint8_t> &data)
{
	data.clear();
	if (!file.open())
		return false;
	if (!file.resourceRVA() || !file.resourceSize())
		return true;

	uint32_t directoryOffset;
	const uint32_t directorySize = file.resourceSize() < MAX_RESOURCE_SECTION ? file.resourceSize() : MAX_RESOURCE_SECTION;
	return file.fileOffsetOf(file.resourceRVA(), directorySize, directoryOffset) && file.read(directoryOffset, directorySize, data);
}

bool hasPEResourceOfType(const std::string &path, const PEResourceId &type)
{
	PEFile file(path);
	std::vector<uint8_t> data;
	if (!readResourceDirectory(file, data))
		return false;
	const ResourceDirectory directory(std::move(data));

	uint32_t typeDirectory;
	bool isDirectory;
	return directory.find(0, type, typeDirectory, isDirectory) && isDirectory && !directory.isEmpty(typeDirectory);
}

bool findPEResource(const std::string &path, const PEResourceId &type, const PEResourceId &name,
	bool &found, PEResourceLocation &location)
{
	found = false;
	PEFile file(path);
	std::vector<uint8_t> data;
	if (!readResourceDirectory(file, data))
		return false;
	const ResourceDirectory directory(std::move(data));

	// Type, then name, then language
	uint32_t typeDirectory, nameDirectory, entry;
	bool isDirectory;
	if (!directory.find(0, type, typeDirectory, isDirectory) || !isDirectory
		|| !directory.find(typeDirectory, name, nameDirectory, isDirectory) || !isDirectory
		|| !directory.findLanguage(nameDirectory, entry))
		return true;

	uint32_t rva, size, offset;
	if (!directory.dataEntry(entry, rva, size) || !file.fileOffsetOf(rva, size, offset))
		return false;
	found = true;
	location.fileOffset = offset;
	location.size = size;
	return true;
}

bool readPEResource(const std::string &path, const PEResourceId &type, const PEResourceId &name,
	size_t maxSize, bool &found, std::string &data)
{
	data.clear();
	PEResourceLocation location;
	if (!findPEResource(path, type, name, found, location))
		return false;
	if (!found)
		return true;
	if (location.size > maxSize)
	{
		found = false;
		return false;
	}

	std::vector<uint8_t> bytes;
	if (!PEFile(path).read(location.fileOffset, location.size, bytes))
	{
		found = false;
		return false;
	}
	data.assign(bytes.begin(), bytes.end());
	return true;
}

std::string readPEVersion(const std::string &path)
{
	// VS_VERSION_INFO: its length, its value's length and type, the key in
	// UTF-16 with its terminator, padding to 32 bits, and then VS_FIXEDFILEINFO
	static const size_t FIXED_INFO = 40;
	static const size_t FIXED_INFO_SIZE = 52;
	bool found = false;
	std::string data;
	if (path.empty() || !readPEResource(path, 16, 1, 1024 * 1024, found, data) || !found  // RT_VERSION, VS_VERSION_INFO
		|| data.size() < FIXED_INFO + FIXED_INFO_SIZE)
		return std::string();
	const uint8_t *p = (const uint8_t *)data.data();
	if (read16(p + 2) < FIXED_INFO_SIZE || read32(p + FIXED_INFO) != 0xFEEF04BD)
		return std::string();
	const uint32_t ms = read32(p + FIXED_INFO + 8), ls = read32(p + FIXED_INFO + 12);
	return std::to_string(ms >> 16) + "." + std::to_string(ms & 0xFFFF) + "." + std::to_string(ls >> 16) + "." + std::to_string(ls & 0xFFFF);
}
