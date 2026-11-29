/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// CrashLog.cpp : The log written when the game crashes. See CrashLog.h.
// Written for MPQDraft in 2026, replacing ExceptionHandlers.cpp, whose license
// wasn't known.

#include "dll/CrashLog.h"
#include "common/QDebug.h"
#include <tlhelp32.h>
#include <stdio.h>

// The most frames of the call stack the log follows, and how much of the stack and the code it shows
static const int MAX_FRAMES = 64;
static const size_t STACK_BYTES = 512;
static const size_t CODE_BYTES_BEFORE = 16;
static const size_t CODE_BYTES = 64;

bool crashIsReadable(const void* lpAddress, size_t nSize)
{
	const UINT_PTR start = (UINT_PTR)lpAddress;
	if (!start || !nSize || start + nSize < start)
		return false;

	// Region by region, as the memory may run across several
	const UINT_PTR end = start + nSize;
	UINT_PTR next = start;
	while (next < end)
	{
		MEMORY_BASIC_INFORMATION mbi;
		if (!VirtualQuery((LPCVOID)next, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT)
			return false;
		if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))
			return false;
		if (!(mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
			return false;

		const UINT_PTR regionEnd = (UINT_PTR)mbi.BaseAddress + mbi.RegionSize;
		if (regionEnd <= next)
			return false;
		next = regionEnd;
	}
	return true;
}

// Checked against its arguments as printf is, so text of the wrong width is caught
static std::string format(const char* lpszFormat, ...) QDEBUG_PRINTF_FORMAT(1, 2);
static std::string format(const char* lpszFormat, ...)
{
	char szText[512];
	va_list args;
	va_start(args, lpszFormat);
	_vsnprintf(szText, sizeof(szText) - 1, lpszFormat, args);
	va_end(args);
	szText[sizeof(szText) - 1] = '\0';
	return szText;
}

// The module an address is in, or NULL
static HMODULE moduleAt(const void* lpAddress, char* lpszPath, DWORD nPathSize)
{
	MEMORY_BASIC_INFORMATION mbi;
	if (!lpAddress || !VirtualQuery(lpAddress, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE || !mbi.AllocationBase)
		return NULL;
	if (!GetModuleFileNameA((HMODULE)mbi.AllocationBase, lpszPath, nPathSize))
		return NULL;
	return (HMODULE)mbi.AllocationBase;
}

std::string crashDescribeAddress(const void* lpAddress)
{
	char szPath[MAX_PATH] = "";
	const HMODULE hModule = moduleAt(lpAddress, szPath, sizeof(szPath));
	if (!hModule)
		return format("0x%08lX", (DWORD)(UINT_PTR)lpAddress);

	const char* lpszName = strrchr(szPath, '\\');
	lpszName = lpszName ? lpszName + 1 : szPath;
	return format("%s+0x%lX", lpszName, (DWORD)((const BYTE*)lpAddress - (const BYTE*)hModule));
}

std::string crashHexDump(const void* lpAddress, size_t nSize)
{
	std::string dump;
	const BYTE* lpBytes = (const BYTE*)lpAddress;
	for (size_t offset = 0; offset < nSize; offset += 16)
	{
		const BYTE* lpLine = lpBytes + offset;
		const size_t nLine = nSize - offset < 16 ? nSize - offset : 16;
		dump += format("%08lX:", (DWORD)(UINT_PTR)lpLine);
		if (!crashIsReadable(lpLine, nLine))
		{
			dump += " (can't be read)\r\n";
			break;
		}

		std::string text;
		for (size_t i = 0; i < 16; i++)
		{
			if (i < nLine)
			{
				dump += format(" %02X", lpLine[i]);
				text += lpLine[i] >= 0x20 && lpLine[i] < 0x7F ? (char)lpLine[i] : '.';
			}
			else
				dump += "   ";
		}
		dump += "  " + text + "\r\n";
	}
	return dump;
}

static const char* exceptionName(DWORD dwCode)
{
	switch (dwCode)
	{
	case EXCEPTION_ACCESS_VIOLATION: return "EXCEPTION_ACCESS_VIOLATION";
	case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
	case EXCEPTION_BREAKPOINT: return "EXCEPTION_BREAKPOINT";
	case EXCEPTION_DATATYPE_MISALIGNMENT: return "EXCEPTION_DATATYPE_MISALIGNMENT";
	case EXCEPTION_FLT_DENORMAL_OPERAND: return "EXCEPTION_FLT_DENORMAL_OPERAND";
	case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
	case EXCEPTION_FLT_INEXACT_RESULT: return "EXCEPTION_FLT_INEXACT_RESULT";
	case EXCEPTION_FLT_INVALID_OPERATION: return "EXCEPTION_FLT_INVALID_OPERATION";
	case EXCEPTION_FLT_OVERFLOW: return "EXCEPTION_FLT_OVERFLOW";
	case EXCEPTION_FLT_STACK_CHECK: return "EXCEPTION_FLT_STACK_CHECK";
	case EXCEPTION_FLT_UNDERFLOW: return "EXCEPTION_FLT_UNDERFLOW";
	case EXCEPTION_GUARD_PAGE: return "EXCEPTION_GUARD_PAGE";
	case EXCEPTION_ILLEGAL_INSTRUCTION: return "EXCEPTION_ILLEGAL_INSTRUCTION";
	case EXCEPTION_IN_PAGE_ERROR: return "EXCEPTION_IN_PAGE_ERROR";
	case EXCEPTION_INT_DIVIDE_BY_ZERO: return "EXCEPTION_INT_DIVIDE_BY_ZERO";
	case EXCEPTION_INT_OVERFLOW: return "EXCEPTION_INT_OVERFLOW";
	case EXCEPTION_INVALID_DISPOSITION: return "EXCEPTION_INVALID_DISPOSITION";
	case EXCEPTION_INVALID_HANDLE: return "EXCEPTION_INVALID_HANDLE";
	case EXCEPTION_NONCONTINUABLE_EXCEPTION: return "EXCEPTION_NONCONTINUABLE_EXCEPTION";
	case EXCEPTION_PRIV_INSTRUCTION: return "EXCEPTION_PRIV_INSTRUCTION";
	case EXCEPTION_SINGLE_STEP: return "EXCEPTION_SINGLE_STEP";
	case EXCEPTION_STACK_OVERFLOW: return "EXCEPTION_STACK_OVERFLOW";
	default: return NULL;
	}
}

// The return addresses on the stack, by following the chain of frames from EBP. Code built without frame pointers leaves anything in EBP, so a frame is only followed while it's on this thread's stack and each goes further up it.
static std::string callStack(const CONTEXT& context)
{
	std::string stack = "  " + crashDescribeAddress((const void*)(UINT_PTR)context.Eip) + "\r\n";

	const NT_TIB* lpTib = (const NT_TIB*)NtCurrentTeb();
	const UINT_PTR stackLow = (UINT_PTR)lpTib->StackLimit, stackHigh = (UINT_PTR)lpTib->StackBase;

	UINT_PTR frame = context.Ebp;
	for (int i = 0; i < MAX_FRAMES; i++)
	{
		if ((frame & 3) || frame < stackLow || frame + 2 * sizeof(DWORD) > stackHigh || !crashIsReadable((const void*)frame, 2 * sizeof(DWORD)))
			break;

		const DWORD* lpFrame = (const DWORD*)frame;
		stack += "  " + crashDescribeAddress((const void*)(UINT_PTR)lpFrame[1]) + "\r\n";
		if (lpFrame[0] <= frame)
			break;
		frame = lpFrame[0];
	}
	return stack;
}

// Each module loaded, with where it is, so addresses in the stack's bytes can be looked up
static std::string moduleList()
{
	std::string list;
	HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
	if (hSnapshot == INVALID_HANDLE_VALUE)
		return "  (can't be listed)\r\n";

	// The tool help functions have no A suffix, so with UNICODE their plain
	// names are the W ones; the paths are written in the system code page, as
	// the program's is
	MODULEENTRY32W entry;
	entry.dwSize = sizeof(entry);
	for (BOOL bMore = Module32FirstW(hSnapshot, &entry); bMore; bMore = Module32NextW(hSnapshot, &entry))
	{
		char szPath[MAX_PATH] = "";
		if (!WideCharToMultiByte(CP_ACP, 0, entry.szExePath, -1, szPath, sizeof(szPath), NULL, NULL))
			szPath[0] = '\0';
		list += format("  %08lX-%08lX %s\r\n", (DWORD)(UINT_PTR)entry.modBaseAddr, (DWORD)(UINT_PTR)entry.modBaseAddr + entry.modBaseSize, szPath);
	}
	CloseHandle(hSnapshot);
	return list;
}

std::string crashFormatLog(const EXCEPTION_RECORD& record, const CONTEXT& context, const std::string& what)
{
	SYSTEMTIME time;
	GetLocalTime(&time);
	char szProgram[MAX_PATH] = "";
	GetModuleFileNameA(NULL, szProgram, sizeof(szProgram));

	std::string log = "MPQDraft crash log\r\n\r\n" + what + "\r\n\r\n";
	log += format("Time: %04u-%02u-%02u %02u:%02u:%02u\r\n", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);
	log += format("Program: %s\r\n", szProgram);

	const char* lpszName = exceptionName(record.ExceptionCode);
	log += format("Exception: %08lX%s%s at ", record.ExceptionCode, lpszName ? " " : "", lpszName ? lpszName : "");
	log += crashDescribeAddress(record.ExceptionAddress) + "\r\n";
	if ((record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION || record.ExceptionCode == EXCEPTION_IN_PAGE_ERROR) && record.NumberParameters >= 2)
	{
		const ULONG_PTR access = record.ExceptionInformation[0];
		log += format("Tried to %s 0x%08lX\r\n", access == 0 ? "read" : access == 8 ? "run code at" : "write", (DWORD)record.ExceptionInformation[1]);
	}

	log += "\r\nRegisters:\r\n";
	log += format("EAX=%08lX EBX=%08lX ECX=%08lX EDX=%08lX\r\n", context.Eax, context.Ebx, context.Ecx, context.Edx);
	log += format("ESI=%08lX EDI=%08lX EBP=%08lX ESP=%08lX\r\n", context.Esi, context.Edi, context.Ebp, context.Esp);
	log += format("EIP=%08lX EFLAGS=%08lX\r\n", context.Eip, context.EFlags);

	log += "\r\nCall stack, as far as it can be followed:\r\n" + callStack(context);
	log += "\r\nStack:\r\n" + crashHexDump((const void*)(UINT_PTR)context.Esp, STACK_BYTES);
	log += "\r\nCode:\r\n" + crashHexDump((const BYTE*)(UINT_PTR)context.Eip - CODE_BYTES_BEFORE, CODE_BYTES);
	log += "\r\nModules:\r\n" + moduleList();
	return log;
}

std::string crashWriteLog(const std::string& text)
{
	char szFolder[MAX_PATH] = "";
	const DWORD nFolder = GetTempPathA(sizeof(szFolder), szFolder);
	if (!nFolder || nFolder >= sizeof(szFolder))
		return "";

	SYSTEMTIME time;
	GetLocalTime(&time);
	const std::string name = format("%sMPQDraft crash %04u-%02u-%02u %02u.%02u.%02u (%lu)", szFolder,
		time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond, GetCurrentProcessId());

	// A name of its own, even if this process crashed in the same second before, such as in several plugins' calls
	for (int i = 1; i < 100; i++)
	{
		const std::string path = i == 1 ? name + ".txt" : format("%s %d.txt", name.c_str(), i);
		HANDLE hFile = CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
		if (hFile == INVALID_HANDLE_VALUE)
		{
			if (GetLastError() == ERROR_FILE_EXISTS)
				continue;
			return "";
		}

		DWORD nWritten = 0;
		const BOOL bWritten = WriteFile(hFile, text.data(), (DWORD)text.size(), &nWritten, NULL) && nWritten == text.size();
		CloseHandle(hFile);
		return bWritten ? path : "";
	}
	return "";
}
