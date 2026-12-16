/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

#include "common/QInjectDLL.h"
#include <assert.h>
#include <stddef.h>

/*
	How it works: a loader function in assembly, and its data, are written to memory allocated in the target process. The target thread's stack and instruction pointer are set up as if it had called the loader, which loads the DLL, calls the function in it, if there is one, and returns to where the thread was.
*/

#define LOADER_MAX_SIZE 256
#define PATCHER_DATA_ALIGNMENT 16
// PATCHER_DATA_ALIGNMENT must be a power of 2
#define ALIGN_PATCHER_DATA(x) (((UINT_PTR)x + PATCHER_DATA_ALIGNMENT - 1) & ~(PATCHER_DATA_ALIGNMENT - 1))

struct LOADERFUNCTIONPARAMS
{
	FARPROC lpfnLoadLibraryA;
	FARPROC lpfnGetLastError;
	FARPROC lpfnExitProcess;

	DWORD nPatcherOffset;	// From the DLL's start, or 0 for no function
	DWORD nPatcherDataLen;

	char szDLLFilePath[MAX_PATH];

	BYTE fnLoaderFunction[LOADER_MAX_SIZE];

	BYTE byPatcherData[PATCHER_DATA_ALIGNMENT];
};

// The stack as the loader function finds it
struct LOADERSTACKFRAME
{
	LPCVOID lpReturnAddress;
	LOADERFUNCTIONPARAMS *lpParams;
};

// Runs in the target process. Only its own code is copied there, so it can only call functions it's given pointers to, and has to be in assembly, as a compiler could make it depend on something else.
// ** NOT 64-BIT COMPATIBLE **
#if !defined(__GNUC__) || !defined(__i386__)
#error "The loader is only written for GCC (MinGW) for 32-bit x86"
#endif
// The assembly reads lpParams from the stack itself
void __attribute__((naked)) __attribute__((stdcall)) LoaderFunction(IN const LOADERFUNCTIONPARAMS *lpParams __attribute__((unused)))
{
	__asm__ __volatile__ (
		"pushl %%ebp\n\t"
		"movl %%esp, %%ebp\n\t"
		"pushal\n\t"

		// Load the DLL
		"movl 8(%%ebp), %%ebx\n\t"  // lpParams is at [ebp+8]
		"leal %c[szDLLFilePath](%%ebx), %%edx\n\t"
		"pushl %%edx\n\t"
		"call *%c[lpfnLoadLibraryA](%%ebx)\n\t"

		"testl %%eax, %%eax\n\t"
		"jne LibraryLoaded\n\t"

	"KillProcess:\n\t"
		// If that fails, end the process with GetLastError's code
		"call *%c[lpfnGetLastError](%%ebx)\n\t"
		"pushl %%eax\n\t"
		"call *%c[lpfnExitProcess](%%ebx)\n\t"

	"LibraryLoaded:\n\t"
		// Call the DLL's function, if there is one
		"cmpl $0, %c[nPatcherOffset](%%ebx)\n\t"
		"je Done\n\t"
		"leal %c[byPatcherData](%%ebx), %%ecx\n\t"
		"addl $%c[align_minus_1], %%ecx\n\t"  // Align the data on a 16 byte boundary
		"andl $%c[align_mask], %%ecx\n\t"
		"movl %c[nPatcherDataLen](%%ebx), %%edx\n\t"
		"addl %c[nPatcherOffset](%%ebx), %%eax\n\t"
		"pushl %%edx\n\t"
		"pushl %%ecx\n\t"
		"call *%%eax\n\t"

		"testl %%eax, %%eax\n\t"
		"je KillProcess\n\t"

	"Done:\n\t"
		// Return, removing the parameter (stdcall)
		"popal\n\t"
		"movl %%ebp, %%esp\n\t"
		"popl %%ebp\n\t"
		"ret $4\n\t"
		:
		: [szDLLFilePath]    "i" (offsetof(LOADERFUNCTIONPARAMS, szDLLFilePath)),
		  [lpfnLoadLibraryA] "i" (offsetof(LOADERFUNCTIONPARAMS, lpfnLoadLibraryA)),
		  [lpfnGetLastError] "i" (offsetof(LOADERFUNCTIONPARAMS, lpfnGetLastError)),
		  [lpfnExitProcess]  "i" (offsetof(LOADERFUNCTIONPARAMS, lpfnExitProcess)),
		  [nPatcherOffset]   "i" (offsetof(LOADERFUNCTIONPARAMS, nPatcherOffset)),
		  [byPatcherData]    "i" (offsetof(LOADERFUNCTIONPARAMS, byPatcherData)),
		  [nPatcherDataLen]  "i" (offsetof(LOADERFUNCTIONPARAMS, nPatcherDataLen)),
		  [align_minus_1]    "i" (PATCHER_DATA_ALIGNMENT - 1),
		  [align_mask]       "i" (~(PATCHER_DATA_ALIGNMENT - 1))
	);
}

// Finds where a function really is, as its code is copied into another process. A compiler or linker may give the address of a stub that jumps to it instead.
// ** NOT 64-BIT COMPATIBLE **
LPCVOID GetTrueFunctionAddress(IN LPCVOID lpFunction)
{
	assert(lpFunction);

	const BYTE *lpCurFunc = (const BYTE *)lpFunction, *lpNextFunc = lpCurFunc;

	do
	{
		lpCurFunc = lpNextFunc;

		BYTE byOpcode = lpCurFunc[0];

		if (byOpcode == 0xE9)	// JMP rel32
			// Counted from the next instruction, 5 bytes on
			lpNextFunc = lpCurFunc + 5 + *(UINT_PTR *)(lpCurFunc + 1);
		else if (byOpcode == 0xFF)
		{
			BYTE byModRM = lpCurFunc[1];
			if (byModRM == 0x25)	// JMP [address]
				// The address of a pointer to the target
				lpNextFunc = **(LPBYTE **)(lpCurFunc + 2);
		}
	} while (lpCurFunc != lpNextFunc);

	return (LPCVOID)lpCurFunc;
}

// Finds the file name and handle of the module a function is in
BOOL GetContainingModule(IN LPCVOID lpFunc, OUT HMODULE *lphModule, OUT LPSTR lpszFileName, IN DWORD nBufferSize)
{
	assert(lpFunc);
	assert(lphModule);
	assert(lpszFileName);
	assert(nBufferSize);

	MEMORY_BASIC_INFORMATION memInfo;
	if (!VirtualQuery(lpFunc, &memInfo, sizeof(memInfo))
		|| memInfo.Type != MEM_IMAGE)
		return FALSE;

	*lphModule = (HMODULE)memInfo.AllocationBase;

	if (!GetModuleFileNameA(*lphModule, lpszFileName, nBufferSize))
		return FALSE;

	return TRUE;
}

BOOL WINAPI InjectDLLIntoProcessV3(IN HANDLE hTargetProcess, IN HANDLE hTargetThread,
	IN OPTIONAL LPCSTR lpDLLFileName, IN OPTIONAL LPPATCHERENTRYPOINT lpfnPatcher,
	IN OPTIONAL LPCVOID lpPatcherData, IN OPTIONAL DWORD nPatcherDataLen)
{
	assert(hTargetProcess);
	assert(hTargetThread);
	assert(lpDLLFileName || lpfnPatcher);
	if (nPatcherDataLen)
		assert(lpPatcherData);

	DWORD nPatcherRVA = 0;
	char szDLLFileName[MAX_PATH] = "";

	if (lpfnPatcher)
	{
		HMODULE hDLL;
		if (!GetContainingModule((LPCVOID)lpfnPatcher, &hDLL, szDLLFileName, sizeof(szDLLFileName)))
			return FALSE;

		lpDLLFileName = szDLLFileName;
		nPatcherRVA = (DWORD)(((UINT_PTR)lpfnPatcher - (UINT_PTR)hDLL) & 0xFFFFFFFF);
	}

	CONTEXT ctxTarget;
	LOADERSTACKFRAME LoaderStack;
	LOADERFUNCTIONPARAMS LoaderParams;

	ZeroMemory(&ctxTarget,    sizeof(ctxTarget));
	ZeroMemory(&LoaderStack,  sizeof(LoaderStack));
	ZeroMemory(&LoaderParams, sizeof(LoaderParams));

	// Without the registers, there's nowhere for the loader to return to, and no stack for it
	ctxTarget.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
	if (!GetThreadContext(hTargetThread, &ctxTarget))
		return FALSE;

	LoaderStack.lpReturnAddress = (LPCVOID)ctxTarget.Eip;

	HMODULE hKernel = GetModuleHandleA("kernel32");

	LoaderParams.lpfnLoadLibraryA = GetProcAddress(hKernel, "LoadLibraryA");
	LoaderParams.lpfnGetLastError = GetProcAddress(hKernel, "GetLastError");
	LoaderParams.lpfnExitProcess  = GetProcAddress(hKernel, "ExitProcess");

	LoaderParams.nPatcherOffset = nPatcherRVA;
	LoaderParams.nPatcherDataLen = nPatcherDataLen;

	strncpy(LoaderParams.szDLLFilePath, lpDLLFileName, MAX_PATH - 1);
	LoaderParams.szDLLFilePath[MAX_PATH - 1] = '\0';

	LPCVOID lpvLoaderCode = GetTrueFunctionAddress((LPCVOID)LoaderFunction);
	memcpy(&LoaderParams.fnLoaderFunction, lpvLoaderCode, LOADER_MAX_SIZE);

	// Only writable until it's been written, as security software flags memory that is both writable and executable
	const SIZE_T nLoaderSize = sizeof(LOADERFUNCTIONPARAMS) + nPatcherDataLen;
	LOADERFUNCTIONPARAMS *lpLoaderParams = (LOADERFUNCTIONPARAMS *)VirtualAllocEx(hTargetProcess, NULL, nLoaderSize, MEM_COMMIT, PAGE_READWRITE);
	if (!lpLoaderParams)
		return FALSE;

	LoaderStack.lpParams = lpLoaderParams;

	// The loader's stack frame
	ctxTarget.Esp -= sizeof(LOADERSTACKFRAME);
	ctxTarget.Eip = (DWORD)LoaderStack.lpParams->fnLoaderFunction;

	if (!SetThreadContext(hTargetThread, &ctxTarget))
		return FALSE;

	LPVOID lpLoaderData = (LPVOID)ALIGN_PATCHER_DATA(&lpLoaderParams->byPatcherData);
	if (!WriteProcessMemory(hTargetProcess, lpLoaderParams, &LoaderParams, sizeof(LoaderParams), NULL))
		return FALSE;
	if (nPatcherDataLen && !WriteProcessMemory(hTargetProcess, lpLoaderData, lpPatcherData, nPatcherDataLen, NULL))
		return FALSE;

	if (!WriteProcessMemory(hTargetProcess, (LPVOID)ctxTarget.Esp,
		&LoaderStack, sizeof(LoaderStack), NULL))
	{
		return FALSE;
	}

	// The loader and the patcher only read this memory, so it can now be made executable and read-only
	DWORD dwOldProtect;
	if (!VirtualProtectEx(hTargetProcess, lpLoaderParams, nLoaderSize, PAGE_EXECUTE_READ, &dwOldProtect))
		return FALSE;

	return TRUE;
}
