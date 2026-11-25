/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

// tst_hookapi.cpp : Tests that the import table walk returns failure instead
// of crashing the game when a module's tables run into memory that can't be
// read. The walk runs on module images built here, with an unreadable page
// after them.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <cstring>
#include "common/QHookAPI.h"

namespace
{
	const DWORD PAGE = 0x1000;
	// The last page of a fake image, which can be made unreadable
	const DWORD LAST_PAGE = 2 * PAGE;

	void WINAPI replacement() {}

	// A module image with just enough of the PE format for the import table walk
	class FakeImage
	{
	public:
		FakeImage()
		{
			base = (BYTE *)VirtualAlloc(NULL, 3 * PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);

			PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)base;
			dos->e_magic = IMAGE_DOS_SIGNATURE;
			dos->e_lfanew = 0x80;

			PIMAGE_NT_HEADERS nt = ntHeaders();
			nt->Signature = IMAGE_NT_SIGNATURE;
			nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR_MAGIC;
			nt->OptionalHeader.NumberOfRvaAndSizes = IMAGE_NUMBEROF_DIRECTORY_ENTRIES;
		}

		~FakeImage() { VirtualFree(base, 0, MEM_RELEASE); }

		HMODULE module() const { return (HMODULE)base; }

		PIMAGE_NT_HEADERS ntHeaders() const { return (PIMAGE_NT_HEADERS)(base + 0x80); }

		// Points the import directory at descriptors starting at rva
		PIMAGE_IMPORT_DESCRIPTOR setImports(DWORD rva, DWORD size = PAGE)
		{
			IMAGE_DATA_DIRECTORY &dir = ntHeaders()->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
			dir.VirtualAddress = rva;
			dir.Size = size;
			return (PIMAGE_IMPORT_DESCRIPTOR)(base + rva);
		}

		// Copies bytes into the image, without a terminator unless it's included
		void put(DWORD rva, const void *data, size_t size) { memcpy(base + rva, data, size); }

		FARPROC *thunks(DWORD rva) { return (FARPROC *)(base + rva); }

		void blockLastPage()
		{
			DWORD oldProtection;
			QVERIFY(VirtualProtect(base + LAST_PAGE, PAGE, PAGE_NOACCESS, &oldProtection));
		}

	private:
		BYTE *base;
	};

	FARPROC original()
	{
		return GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetTickCount");
	}

	DWORD patch(const FakeImage &image)
	{
		return PatchImportEntry(image.module(), "kernel32.dll", original(), (FARPROC)replacement, FALSE);
	}
}

class HookTests : public QObject
{
	Q_OBJECT

private slots:
	void patchesTheMatchingImport()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(0x1000);
		image.put(0x1800, "kernel32.dll", 13);
		desc[0].Name = 0x1800;
		desc[0].FirstThunk = 0x1900;
		image.thunks(0x1900)[0] = (FARPROC)1;
		image.thunks(0x1900)[1] = original();

		QCOMPARE(patch(image), DWORD(1));
		QVERIFY(image.thunks(0x1900)[0] == (FARPROC)1);
		QVERIFY(image.thunks(0x1900)[1] == (FARPROC)replacement);
	}

	void readsTablesEndingAtUnreadableMemory()
	{
		FakeImage image;
		const DWORD descRva = LAST_PAGE - 2 * sizeof(IMAGE_IMPORT_DESCRIPTOR);
		const DWORD nameRva = descRva - 13;
		const DWORD thunkRva = nameRva - 2 * sizeof(FARPROC);

		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(descRva);
		image.put(nameRva, "kernel32.dll", 13);
		desc[0].Name = nameRva;
		desc[0].FirstThunk = thunkRva;
		image.thunks(thunkRva)[0] = original();
		image.blockLastPage();

		QCOMPARE(patch(image), DWORD(1));
		QVERIFY(image.thunks(thunkRva)[0] == (FARPROC)replacement);
	}

	void failsOnHeadersInUnreadableMemory()
	{
		FakeImage image;
		((PIMAGE_DOS_HEADER)image.module())->e_lfanew = LAST_PAGE;
		image.blockLastPage();

		QCOMPARE(patch(image), DWORD(-1));
	}

	void failsOnDescriptorsRunningIntoUnreadableMemory()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(LAST_PAGE - sizeof(IMAGE_IMPORT_DESCRIPTOR));
		image.put(0x1000, "kernel32.dll", 13);
		desc[0].Name = 0x1000;
		desc[0].FirstThunk = 0x1100;  // An empty table
		image.blockLastPage();

		QCOMPARE(patch(image), DWORD(-1));
	}

	void failsOnNameRunningIntoUnreadableMemory()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(0x1000);
		image.put(LAST_PAGE - 4, "kern", 4);
		desc[0].Name = LAST_PAGE - 4;
		desc[0].FirstThunk = 0x1100;
		image.blockLastPage();

		QCOMPARE(patch(image), DWORD(-1));
	}

	void failsOnThunksRunningIntoUnreadableMemory()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(0x1000);
		image.put(0x1800, "kernel32.dll", 13);
		desc[0].Name = 0x1800;
		desc[0].FirstThunk = LAST_PAGE - 2 * sizeof(FARPROC);
		image.thunks(LAST_PAGE - 2 * sizeof(FARPROC))[0] = (FARPROC)1;
		image.thunks(LAST_PAGE - 2 * sizeof(FARPROC))[1] = (FARPROC)2;
		image.blockLastPage();

		QCOMPARE(patch(image), DWORD(-1));
	}
};

QTEST_GUILESS_MAIN(HookTests)
#include "tst_hookapi.moc"
