/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

// tst_hookapi.cpp : Tests the import table walk on module images built here:
// that it returns failure instead of crashing the game when a module's tables
// run into memory that can't be read, with an unreadable page after them; that
// it reads the tables as Windows does; and how it changes the pages it writes.

#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <QtTest>
#include <cstring>
#include <vector>
#include "common/QHookAPI.h"
#include "common/FunctionCast.h"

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

	FARPROC kernel32Function(const char *name)
	{
		return GetProcAddress(GetModuleHandleA("kernel32.dll"), name);
	}

	// Records the calls QHookAPI makes to a kernel32 function, by hooking this
	// test program's own import table, which QHookAPI's calls go through
	template <typename Function>
	class CallRecorder
	{
	public:
		CallRecorder(const char *name, Function recorder)
			: real(FunctionCast<Function>(kernel32Function(name))), recorder(recorder)
		{
			current = this;
			hooked = PatchImportEntry(GetModuleHandleA(NULL), "kernel32.dll", FunctionCast<FARPROC>(real), FunctionCast<FARPROC>(recorder), FALSE) != DWORD(-1);
		}

		~CallRecorder()
		{
			PatchImportEntry(GetModuleHandleA(NULL), "kernel32.dll", FunctionCast<FARPROC>(recorder), FunctionCast<FARPROC>(real), FALSE);
			current = NULL;
		}

		static CallRecorder *current;
		bool hooked;
		Function real;
		bool recording = false;
		std::vector<DWORD> values;

	private:
		Function recorder;
	};
	template <typename Function> CallRecorder<Function> *CallRecorder<Function>::current = NULL;

	typedef BOOL (WINAPI *VirtualProtectFunction)(LPVOID, SIZE_T, DWORD, PDWORD);
	typedef BOOL (WINAPI *ReadProcessMemoryFunction)(HANDLE, LPCVOID, LPVOID, SIZE_T, SIZE_T *);

	// Notes the protection each call asks for
	BOOL WINAPI recordVirtualProtect(LPVOID address, SIZE_T size, DWORD protection, PDWORD oldProtection)
	{
		CallRecorder<VirtualProtectFunction> *recorder = CallRecorder<VirtualProtectFunction>::current;
		if (recorder->recording)
			recorder->values.push_back(protection);
		return recorder->real(address, size, protection, oldProtection);
	}

	// Notes how much each call reads
	BOOL WINAPI recordReadProcessMemory(HANDLE process, LPCVOID address, LPVOID buffer, SIZE_T size, SIZE_T *read)
	{
		CallRecorder<ReadProcessMemoryFunction> *recorder = CallRecorder<ReadProcessMemoryFunction>::current;
		if (recorder->recording)
			recorder->values.push_back((DWORD)size);
		return recorder->real(process, address, buffer, size, read);
	}

	bool isExecutable(DWORD protection)
	{
		return (protection & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
	}

	DWORD protectionOf(const void *address)
	{
		MEMORY_BASIC_INFORMATION mbi;
		return VirtualQuery(address, &mbi, sizeof(mbi)) ? mbi.Protect : 0;
	}

	void WINAPI otherReplacement() {}

	// A visitor that replaces original() with replacement(), in tables of kernel32's functions
	BOOL wantsKernel32(void *, HMODULE hExportModule)
	{
		return hExportModule == GetModuleHandleA("kernel32.dll");
	}

	BOOL replaceOriginal(void *lpContext, HMODULE, FARPROC pfnCurrent, FARPROC *lppfnNew)
	{
		++*(int *)lpContext;
		if (pfnCurrent != original())
			return FALSE;
		*lppfnNew = (FARPROC)replacement;
		return TRUE;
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

	// The Windows loader reads descriptors up to the empty one, whatever size
	// the header gives the table, which some linkers and packers get wrong
	void patchesDescriptorsPastTheDirectorysSize()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(0x1000, sizeof(IMAGE_IMPORT_DESCRIPTOR));
		image.put(0x1700, "ntdll.dll", 10);
		desc[0].Name = 0x1700;
		desc[0].FirstThunk = 0x1a00;  // An empty table
		image.put(0x1800, "kernel32.dll", 13);
		desc[1].Name = 0x1800;
		desc[1].FirstThunk = 0x1900;
		image.thunks(0x1900)[0] = original();

		QCOMPARE(patch(image), DWORD(1));
		QVERIFY(image.thunks(0x1900)[0] == (FARPROC)replacement);
	}

	// An import table may share a page with code another thread is running.
	// Taking execution away from the page while an entry is written would
	// crash that thread.
	void keepsAnExecutablePageExecutable()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(0x1000);
		image.put(0x1800, "kernel32.dll", 13);
		desc[0].Name = 0x1800;
		desc[0].FirstThunk = 0x1900;
		image.thunks(0x1900)[0] = original();
		DWORD oldProtection;
		QVERIFY(VirtualProtect(image.thunks(0x1900), sizeof(FARPROC), PAGE_EXECUTE_READ, &oldProtection));

		CallRecorder<VirtualProtectFunction> recorder("VirtualProtect", recordVirtualProtect);
		QVERIFY(recorder.hooked);
		recorder.recording = true;
		const DWORD nPatched = patch(image);
		recorder.recording = false;

		QCOMPARE(nPatched, DWORD(1));
		QVERIFY(image.thunks(0x1900)[0] == (FARPROC)replacement);
		QVERIFY(!recorder.values.empty());
		for (DWORD protection : recorder.values)
			QVERIFY2(isExecutable(protection), qPrintable(QString("Asked for protection 0x%1").arg(protection, 0, 16)));
		QCOMPARE(protectionOf(image.thunks(0x1900)), DWORD(PAGE_EXECUTE_READ));
	}

	void restoresAReadOnlyPage()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(0x1000);
		image.put(0x1800, "kernel32.dll", 13);
		desc[0].Name = 0x1800;
		desc[0].FirstThunk = 0x1900;
		image.thunks(0x1900)[0] = original();
		DWORD oldProtection;
		QVERIFY(VirtualProtect(image.thunks(0x1900), sizeof(FARPROC), PAGE_READONLY, &oldProtection));

		QCOMPARE(patch(image), DWORD(1));
		QVERIFY(image.thunks(0x1900)[0] == (FARPROC)replacement);
		QCOMPARE(protectionOf(image.thunks(0x1900)), DWORD(PAGE_READONLY));
	}

	void patchesSeveralFunctionsInOnePass()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(0x1000);
		image.put(0x1800, "kernel32.dll", 13);
		desc[0].Name = 0x1800;
		desc[0].FirstThunk = 0x1900;
		image.thunks(0x1900)[0] = kernel32Function("GetCurrentProcessId");
		image.thunks(0x1900)[1] = original();
		image.thunks(0x1900)[2] = kernel32Function("GetCurrentProcessId");

		IMPORTHOOK hooks[2] = {
			{ GetModuleHandleA("kernel32.dll"), original(), (FARPROC)replacement, 0 },
			{ GetModuleHandleA("kernel32.dll"), kernel32Function("GetCurrentProcessId"), (FARPROC)otherReplacement, 0 },
		};
		ModuleSet modules;
		QCOMPARE(PatchImportEntries(image.module(), hooks, 2, &modules, FALSE), DWORD(3));
		QCOMPARE(hooks[0].nPatched, DWORD(1));
		QCOMPARE(hooks[1].nPatched, DWORD(2));
		QVERIFY(image.thunks(0x1900)[0] == (FARPROC)otherReplacement);
		QVERIFY(image.thunks(0x1900)[1] == (FARPROC)replacement);
		QVERIFY(image.thunks(0x1900)[2] == (FARPROC)otherReplacement);
	}

	// A hook whose module isn't imported patches nothing, and doesn't stop the others
	void skipsHooksOfModulesNotImported()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(0x1000);
		image.put(0x1800, "kernel32.dll", 13);
		desc[0].Name = 0x1800;
		desc[0].FirstThunk = 0x1900;
		image.thunks(0x1900)[0] = original();

		HMODULE hNtdll = GetModuleHandleA("ntdll.dll");
		IMPORTHOOK hooks[2] = {
			{ hNtdll, GetProcAddress(hNtdll, "NtClose"), (FARPROC)otherReplacement, 0 },
			{ GetModuleHandleA("kernel32.dll"), original(), (FARPROC)replacement, 0 },
		};
		ModuleSet modules;
		QCOMPARE(PatchImportEntries(image.module(), hooks, 2, &modules, FALSE), DWORD(1));
		QCOMPARE(hooks[0].nPatched, DWORD(0));
		QCOMPARE(hooks[1].nPatched, DWORD(1));
	}

	// Reading each entry with a call of its own made hooking a game take
	// thousands of system calls, again for each DLL it loaded
	void readsAThunkTableInFewCalls()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(0x1000);
		image.put(0x1080, "kernel32.dll", 13);
		desc[0].Name = 0x1080;
		desc[0].FirstThunk = 0x1100;
		const DWORD nThunks = 500;
		for (DWORD i = 0; i < nThunks; i++)
			image.thunks(0x1100)[i] = (FARPROC)(UINT_PTR)(i + 1);
		image.thunks(0x1100)[nThunks - 1] = original();

		CallRecorder<ReadProcessMemoryFunction> recorder("ReadProcessMemory", recordReadProcessMemory);
		QVERIFY(recorder.hooked);
		recorder.recording = true;
		const DWORD nPatched = patch(image);
		recorder.recording = false;

		QCOMPARE(nPatched, DWORD(1));
		QVERIFY(image.thunks(0x1100)[nThunks - 1] == (FARPROC)replacement);
		QVERIFY2(recorder.values.size() < 20, qPrintable(QString("%1 reads").arg(recorder.values.size())));
	}

	// The table plugins' hooks are put in with is read the same way
	void patchesOneTableAsTheVisitorDecides()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(0x1000, sizeof(IMAGE_IMPORT_DESCRIPTOR));
		image.put(0x1700, "ntdll.dll", 10);
		desc[0].Name = 0x1700;
		desc[0].FirstThunk = 0x1a00;
		image.thunks(0x1a00)[0] = original();  // Not a table of kernel32's
		image.put(0x1800, "kernel32.dll", 13);
		desc[1].Name = 0x1800;
		desc[1].FirstThunk = 0x1900;
		image.thunks(0x1900)[0] = (FARPROC)1;
		image.thunks(0x1900)[1] = original();

		int nAsked = 0;
		const IMPORTVISITOR visitor = { wantsKernel32, replaceOriginal, &nAsked };
		QCOMPARE(PatchImportTable(image.module(), &visitor), DWORD(1));
		QCOMPARE(nAsked, 2);
		QVERIFY(image.thunks(0x1900)[0] == (FARPROC)1);
		QVERIFY(image.thunks(0x1900)[1] == (FARPROC)replacement);
		QVERIFY(image.thunks(0x1a00)[0] == original());
	}

	void patchingOneTableFailsOnUnreadableMemory()
	{
		FakeImage image;
		PIMAGE_IMPORT_DESCRIPTOR desc = image.setImports(LAST_PAGE - sizeof(IMAGE_IMPORT_DESCRIPTOR));
		image.put(0x1000, "kernel32.dll", 13);
		desc[0].Name = 0x1000;
		desc[0].FirstThunk = 0x1100;
		image.blockLastPage();

		int nAsked = 0;
		const IMPORTVISITOR visitor = { wantsKernel32, replaceOriginal, &nAsked };
		QCOMPARE(PatchImportTable(image.module(), &visitor), DWORD(-1));
	}
};

QTEST_GUILESS_MAIN(HookTests)
#include "tst_hookapi.moc"
