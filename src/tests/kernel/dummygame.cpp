/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// dummygame.cpp : A stand-in for a game, for testing the patching kernel.
//
// It imports Storm the way a game does, so that the kernel's import table hooks
// apply to it. Each argument is a command, and each result is added to the file
// named by MPQDRAFT_TEST_REPORT as a "key=value" line straight away, so that a
// crash leaves a record of how far it got:
//
//   open:<path>      Opens an archive, keeping the handle for readfrom and close
//   openerror:<path> As open, and if it fails, reports the error code as
//                    "openerror.code=<code>"
//   openat:<priority>:<path>  Opens an archive with that priority
//   openinmpq:<path> Opens an archive with SFileOpenFileAsArchive, which the fake
//                    Storm takes as a path
//   openpath:<path>  Opens an archive with SFileOpenPathAsArchive
//   openinmpqfrom:<name>  As openinmpq, asking for the archive by that name
//                    inside the last archive opened
//   openpathfrom:<name>  As openpath, asking for the last archive opened
//   openpathlate:<name>  As openpathfrom, by having LateReader.dll, which
//                    imports SFileOpenPathAsArchive, make the call
//   close            Closes the last archive opened
//   read:<name>      Reads a file from whichever archive Storm chooses
//   crash            Crashes, in the game's own code
//   readfrom:<name>  Reads a file, asking for the last archive opened
//   readvia:<name>   Reads a file, opening it with a pointer from GetProcAddress
//   readlate:<name>  Loads LateReader.dll, which imports Storm, with
//                    LoadLibraryA, and has it read a file
//   readlatew:<name>, readlateex:<name>, readlateexw:<name>  As readlate,
//                    loading it with LoadLibraryW, LoadLibraryExA or
//                    LoadLibraryExW
//   readlateexwvia:<name>  As readlateexw, using a pointer from GetProcAddress
//   loaddata:<file>  Loads a DLL as a data file with LoadLibraryExA, as a
//                    game might to read its resources, and reports whether
//                    that worked
//   sleep:<ms>       Waits
//   waitfor:<path>   Waits until that file exists, for at most 30 seconds, so
//                    a test can say when the game goes on
//   proc:<module>:<function>  Looks up a function with GetProcAddress, by name or
//                    as #<ordinal>. The module is storm or kernel32. Reports
//                    "found" or "null".
//   kernelordinal:<name>  Looks up a Kernel32 function by its real ordinal, and
//                    reports whether that gives the same as looking up its name
//   openvia:<path>   Opens an archive using a pointer from GetProcAddress
//   openunhooked:<path>  Opens an archive with SFileOpenPathAsArchive, found in
//                    Storm's export table rather than through GetProcAddress, so
//                    that MPQDraft doesn't see it, as when the game imports a
//                    function MPQDraft doesn't hook
//   writableexec     Counts the memory blocks the process allocated itself that
//                    are both writable and executable
//   spawn            Starts this program again with the commands after this
//                    one, as a game that restarts itself does, waits for it,
//                    and runs no more commands itself
//   spawnvia         As spawn, using a pointer to CreateProcessA from GetProcAddress
//   spawnexe:<path>  As spawn, but starts another program, as a launcher does
//   startexe:<path>  As spawnexe, but doesn't wait for it, so the game can end
//                    while the other program runs on
//   closeatexit:<path>  Has ExitCloser.dll, which the game imports, close the
//                    last archive opened and open this one while it's
//                    unloaded, after MPQDraft's DLL, when the game exits
//   readatexit:<name>  Has ExitCloser.dll read a file from whichever archive
//                    Storm chooses while it's unloaded, after MPQDraft's DLL,
//                    when the game exits, and report "exitread.<name>"
//   startupinfo      Reports "startupinfo=<flags>", the STARTUPINFO flags the
//                    game was started with
//   exit             Reports "exiting=1", then ends the game with ExitProcess,
//                    without running any later commands
//   window:<title>   Creates a hidden top-level window with that title, keeping
//                    it for show, showvia, showunseen and windowchild
//   windowvisible:<title>  Creates a top-level window that's visible from the
//                    start
//   windowwide:<title>  As windowvisible, with CreateWindowExW
//   windowvia:<title>  As windowvisible, using a pointer from GetProcAddress
//   windowchild:<title>  Creates a visible child of the last window
//   windowmessage:<title>  Creates a message-only window with the visible style
//   windowbad        Tries to create a window of a class that doesn't exist, and
//                    reports the error code
//   show             Shows the last window with ShowWindow
//   showvia          Shows the last window, using a pointer from GetProcAddress
//   showunseen       Shows the last window with SetWindowPos, which MPQDraft
//                    doesn't hook
//
// The last line is "finished=1", if it gets that far.

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "common/FunctionCast.h"

extern "C" {
BOOL WINAPI SFileOpenArchive(LPCSTR lpFileName, DWORD dwPriority, DWORD dwFlags, HANDLE* lphMPQ);
BOOL WINAPI SFileCloseArchive(HANDLE hMPQ);
BOOL WINAPI SFileOpenFileEx(HANDLE hMPQ, LPCSTR lpFileName, DWORD dwSearchScope, HANDLE* lphFile);
BOOL WINAPI SFileReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nBytes, LPDWORD lpnBytesRead, LPVOID lpOverlapped);
BOOL WINAPI SFileCloseFile(HANDLE hFile);
}

extern "C" __declspec(dllimport) void ArmExitCloser(BOOL (WINAPI *pfnClose)(HANDLE), BOOL (WINAPI *pfnOpen)(LPCSTR, DWORD, DWORD, HANDLE*),
	HANDLE hMPQ, const char* lpszOpenPath);
extern "C" __declspec(dllimport) void ArmExitReader(const char* (*pfnRead)(const char*), const char* lpszName);

static void report(const std::string& key, const std::string& value)
{
	const char* lpszPath = getenv("MPQDRAFT_TEST_REPORT");
	if (!lpszPath)
		return;

	FILE* pFile = fopen(lpszPath, "a");
	if (pFile)
	{
		fprintf(pFile, "%s=%s\n", key.c_str(), value.c_str());
		fclose(pFile);
	}
}

static std::string readFile(HANDLE hMPQ, const char* lpszName)
{
	HANDLE hFile = NULL;
	if (!SFileOpenFileEx(hMPQ, lpszName, 0, &hFile))
		return "(none)";

	char szContents[256];
	DWORD nRead = 0;
	SFileReadFile(hFile, szContents, sizeof(szContents) - 1, &nRead, NULL);
	SFileCloseFile(hFile);
	szContents[nRead] = '\0';
	return szContents;
}

static FARPROC lookUp(HMODULE hModule, const std::string& function)
{
	if (!function.empty() && function[0] == '#')
		return GetProcAddress(hModule, MAKEINTRESOURCEA(atoi(function.c_str() + 1)));
	return GetProcAddress(hModule, function.c_str());
}

// For ExitCloser.dll, which reads through the game's imports, so through MPQDraft's hooks
static const char* readFileForExit(const char* lpszName)
{
	static std::string contents;
	contents = readFile(NULL, lpszName);
	return contents.c_str();
}

static HMODULE moduleNamed(const std::string& name)
{
	return GetModuleHandleA(name == "storm" ? "Storm.dll" : name == "user32" ? "user32.dll" : "kernel32.dll");
}

static const char* const WINDOW_CLASS = "MPQDraftDummyGame";
// The tests run on the developer's desktop, so the windows are tiny, and don't
// take the focus or a place on the taskbar
static const DWORD WINDOW_EX_STYLE = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;

typedef HWND (WINAPI *CreateWindowExAPtr)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);

static void registerWindowClass()
{
	static bool bRegistered = false;
	if (bRegistered)
		return;

	WNDCLASSA windowClass = {};
	windowClass.lpfnWndProc = DefWindowProcA;
	windowClass.hInstance = GetModuleHandleA(NULL);
	windowClass.lpszClassName = WINDOW_CLASS;
	RegisterClassA(&windowClass);
	bRegistered = true;
}

static HWND createWindow(CreateWindowExAPtr pfnCreate, const std::string& title, DWORD dwStyle, HWND hParent)
{
	registerWindowClass();
	return pfnCreate(dwStyle & WS_CHILD ? 0 : WINDOW_EX_STYLE, WINDOW_CLASS, title.c_str(), dwStyle, 0, 0, 1, 1, hParent, NULL, GetModuleHandleA(NULL), NULL);
}

// Finds a function's ordinal in the module's export table
static DWORD findExportOrdinal(HMODULE hModule, const char* lpszName)
{
	const BYTE* pBase = (const BYTE*)hModule;
	const IMAGE_NT_HEADERS* pHeaders = (const IMAGE_NT_HEADERS*)(pBase + ((const IMAGE_DOS_HEADER*)pBase)->e_lfanew);
	const IMAGE_EXPORT_DIRECTORY* pExports = (const IMAGE_EXPORT_DIRECTORY*)(pBase
		+ pHeaders->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);

	const DWORD* pNames = (const DWORD*)(pBase + pExports->AddressOfNames);
	const WORD* pOrdinals = (const WORD*)(pBase + pExports->AddressOfNameOrdinals);
	for (DWORD i = 0; i < pExports->NumberOfNames; i++)
	{
		if (!strcmp((const char*)pBase + pNames[i], lpszName))
			return pExports->Base + pOrdinals[i];
	}

	return 0;
}

// Finds a function by its ordinal in the module's export table, without
// GetProcAddress, which MPQDraft hooks
static FARPROC findExportByOrdinal(HMODULE hModule, DWORD dwOrdinal)
{
	const BYTE* pBase = (const BYTE*)hModule;
	const IMAGE_NT_HEADERS* pHeaders = (const IMAGE_NT_HEADERS*)(pBase + ((const IMAGE_DOS_HEADER*)pBase)->e_lfanew);
	const IMAGE_EXPORT_DIRECTORY* pExports = (const IMAGE_EXPORT_DIRECTORY*)(pBase
		+ pHeaders->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);

	if (dwOrdinal < pExports->Base || dwOrdinal - pExports->Base >= pExports->NumberOfFunctions)
		return NULL;
	const DWORD* pFunctions = (const DWORD*)(pBase + pExports->AddressOfFunctions);
	const DWORD dwAddress = pFunctions[dwOrdinal - pExports->Base];
	return dwAddress ? (FARPROC)(pBase + dwAddress) : NULL;
}

static std::string compareKernelOrdinal(const std::string& name)
{
	HMODULE hKernel32 = moduleNamed("kernel32");
	const DWORD dwOrdinal = findExportOrdinal(hKernel32, name.c_str());
	if (!dwOrdinal)
		return "no such export";

	FARPROC pfnByOrdinal = GetProcAddress(hKernel32, MAKEINTRESOURCEA(dwOrdinal));
	FARPROC pfnByName = GetProcAddress(hKernel32, name.c_str());
	return pfnByOrdinal && pfnByOrdinal == pfnByName ? "same" : "different";
}

// Security software treats memory that can be both written and run as suspicious
static int countWritableExecutableMemory()
{
	int nCount = 0;
	MEMORY_BASIC_INFORMATION memInfo;
	for (const BYTE* lpAddress = NULL; VirtualQuery(lpAddress, &memInfo, sizeof(memInfo)); lpAddress = (const BYTE*)memInfo.BaseAddress + memInfo.RegionSize)
	{
		const DWORD dwProtect = memInfo.Protect & 0xFF;
		if (memInfo.State == MEM_COMMIT && memInfo.Type == MEM_PRIVATE
			&& (dwProtect == PAGE_EXECUTE_READWRITE || dwProtect == PAGE_EXECUTE_WRITECOPY))
			nCount++;
	}
	return nCount;
}

int main(int argc, char** argv)
{
	HANDLE hLastMPQ = NULL;
	HWND hLastWindow = NULL;

	for (int i = 1; i < argc; i++)
	{
		const std::string command = argv[i];
		const size_t colon = command.find(':');
		const std::string name = command.substr(0, colon);
		const std::string argument = colon == std::string::npos ? "" : command.substr(colon + 1);

		if (name == "open")
			report("open", SFileOpenArchive(argument.c_str(), 1000, 0, &hLastMPQ) ? "1" : "0");
		else if (name == "openerror")
		{
			const BOOL bOpened = SFileOpenArchive(argument.c_str(), 1000, 0, &hLastMPQ);
			const DWORD dwError = GetLastError();
			report(name, bOpened ? "1" : "0");
			if (!bOpened)
				report("openerror.code", std::to_string(dwError).c_str());
		}
		else if (name == "openat")
		{
			const size_t separator = argument.find(':');
			const DWORD dwPriority = (DWORD)strtoul(argument.substr(0, separator).c_str(), NULL, 10);
			report("openat", SFileOpenArchive(argument.substr(separator + 1).c_str(), dwPriority, 0, &hLastMPQ) ? "1" : "0");
		}
		else if (name == "openinmpq" || name == "openpath" || name == "openinmpqfrom" || name == "openpathfrom")
		{
			// Not every Storm has these, so they aren't imported. MPQDraft's
			// GetProcAddress hook gives its own versions.
			typedef BOOL (WINAPI *OpenAsArchivePtr)(HANDLE, LPCSTR, DWORD, DWORD, HANDLE*);
			const bool bFromLast = name == "openinmpqfrom" || name == "openpathfrom";
			OpenAsArchivePtr pfnOpen = FunctionCast<OpenAsArchivePtr>(lookUp(moduleNamed("storm"), name.compare(0, 9, "openinmpq") == 0 ? "#293" : "#300"));
			report(name, pfnOpen && pfnOpen(bFromLast ? hLastMPQ : NULL, argument.c_str(), 1000, 0, &hLastMPQ) ? "1" : "0");
		}
		else if (name == "openpathlate")
		{
			typedef BOOL (*OpenPathLatePtr)(HANDLE, const char*, HANDLE*);
			HMODULE hReader = LoadLibraryA("LateReader.dll");
			OpenPathLatePtr pfnOpen = hReader ? FunctionCast<OpenPathLatePtr>(GetProcAddress(hReader, "OpenPathLate")) : NULL;
			report(name, !pfnOpen ? "(no reader)" : pfnOpen(hLastMPQ, argument.c_str(), &hLastMPQ) ? "1" : "0");
		}
		else if (name == "close")
			report("close", SFileCloseArchive(hLastMPQ) ? "1" : "0");
		else if (name == "read")
			report("read." + argument, readFile(NULL, argument.c_str()));
		else if (name == "readfrom")
			report("readfrom." + argument, readFile(hLastMPQ, argument.c_str()));
		else if (name == "readvia")
		{
			typedef BOOL (WINAPI *OpenFileExPtr)(HANDLE, LPCSTR, DWORD, HANDLE*);
			OpenFileExPtr pfnOpen = FunctionCast<OpenFileExPtr>(lookUp(moduleNamed("storm"), "#268"));
			HANDLE hFile = NULL;
			std::string contents = "(none)";
			if (pfnOpen && pfnOpen(NULL, argument.c_str(), 0, &hFile))
			{
				char szContents[256];
				DWORD nRead = 0;
				SFileReadFile(hFile, szContents, sizeof(szContents) - 1, &nRead, NULL);
				SFileCloseFile(hFile);
				contents.assign(szContents, nRead);
			}
			report("readvia." + argument, contents);
		}
		else if (name == "readlate")
		{
			typedef BOOL (*ReadLatePtr)(const char*, char*, DWORD);
			HMODULE hReader = LoadLibraryA("LateReader.dll");
			ReadLatePtr pfnRead = hReader ? FunctionCast<ReadLatePtr>(GetProcAddress(hReader, "ReadLate")) : NULL;
			char szContents[256] = "";
			report("readlate." + argument, !pfnRead ? "(no reader)" : pfnRead(argument.c_str(), szContents, sizeof(szContents)) ? szContents : "(none)");
		}
		else if (name == "readlatew" || name == "readlateex" || name == "readlateexw" || name == "readlateexwvia")
		{
			typedef BOOL (*ReadLatePtr)(const char*, char*, DWORD);
			typedef HMODULE (WINAPI *LoadLibraryExWPtr)(LPCWSTR, HANDLE, DWORD);
			HMODULE hReader = NULL;
			if (name == "readlatew")
				hReader = LoadLibraryW(L"LateReader.dll");
			else if (name == "readlateex")
				hReader = LoadLibraryExA("LateReader.dll", NULL, 0);
			else if (name == "readlateexw")
				hReader = LoadLibraryExW(L"LateReader.dll", NULL, 0);
			else
			{
				LoadLibraryExWPtr pfnLoad = FunctionCast<LoadLibraryExWPtr>(lookUp(moduleNamed("kernel32"), "LoadLibraryExW"));
				hReader = pfnLoad ? pfnLoad(L"LateReader.dll", NULL, 0) : NULL;
			}
			ReadLatePtr pfnRead = hReader ? FunctionCast<ReadLatePtr>(GetProcAddress(hReader, "ReadLate")) : NULL;
			char szContents[256] = "";
			report(name + "." + argument, !pfnRead ? "(no reader)" : pfnRead(argument.c_str(), szContents, sizeof(szContents)) ? szContents : "(none)");
		}
		else if (name == "loaddata")
			report("loaddata", LoadLibraryExA(argument.c_str(), NULL, LOAD_LIBRARY_AS_DATAFILE) ? "1" : "0");
		else if (name == "proc")
		{
			const size_t separator = argument.find(':');
			const std::string module = argument.substr(0, separator);
			const std::string function = argument.substr(separator + 1);
			report("proc." + module + "." + function, lookUp(moduleNamed(module), function) ? "found" : "null");
		}
		else if (name == "kernelordinal")
			report("kernelordinal." + argument, compareKernelOrdinal(argument));
		else if (name == "openvia")
		{
			typedef BOOL (WINAPI *OpenArchivePtr)(LPCSTR, DWORD, DWORD, HANDLE*);
			OpenArchivePtr pfnOpen = FunctionCast<OpenArchivePtr>(lookUp(moduleNamed("storm"), "#266"));
			report("openvia", pfnOpen && pfnOpen(argument.c_str(), 1000, 0, &hLastMPQ) ? "1" : "0");
		}
		else if (name == "openunhooked")
		{
			typedef BOOL (WINAPI *OpenPathPtr)(HANDLE, LPCSTR, DWORD, DWORD, HANDLE*);
			OpenPathPtr pfnOpen = FunctionCast<OpenPathPtr>(findExportByOrdinal(moduleNamed("storm"), 300));
			report("openunhooked", pfnOpen && pfnOpen(NULL, argument.c_str(), 1000, 0, &hLastMPQ) ? "1" : "0");
		}
		else if (name == "window" || name == "windowvisible" || name == "windowchild" || name == "windowmessage")
		{
			const DWORD dwStyle = name == "window" ? WS_POPUP : name == "windowchild" ? WS_CHILD | WS_VISIBLE : WS_POPUP | WS_VISIBLE;
			const HWND hWnd = createWindow(CreateWindowExA, argument, dwStyle,
				name == "windowchild" ? hLastWindow : name == "windowmessage" ? HWND_MESSAGE : NULL);
			if (name == "window")
				hLastWindow = hWnd;
			report(name, hWnd ? "1" : "0");
		}
		else if (name == "windowwide")
		{
			// A class registered with RegisterClassA can be used by either
			registerWindowClass();
			const std::wstring className(WINDOW_CLASS, WINDOW_CLASS + strlen(WINDOW_CLASS));
			const std::wstring title(argument.begin(), argument.end());
			report(name, CreateWindowExW(WINDOW_EX_STYLE, className.c_str(), title.c_str(), WS_POPUP | WS_VISIBLE, 0, 0, 1, 1,
				NULL, NULL, GetModuleHandleW(NULL), NULL) ? "1" : "0");
		}
		else if (name == "windowvia")
		{
			CreateWindowExAPtr pfnCreate = FunctionCast<CreateWindowExAPtr>(lookUp(moduleNamed("user32"), "CreateWindowExA"));
			report(name, pfnCreate && createWindow(pfnCreate, argument, WS_POPUP | WS_VISIBLE, NULL) ? "1" : "0");
		}
		else if (name == "windowbad")
		{
			SetLastError(0);
			const HWND hWnd = CreateWindowExA(0, "MPQDraftNoSuchClass", "", WS_POPUP | WS_VISIBLE, 0, 0, 1, 1, NULL, NULL, GetModuleHandleA(NULL), NULL);
			report(name, hWnd ? "created" : std::to_string(GetLastError()));
		}
		else if (name == "show")
		{
			ShowWindow(hLastWindow, SW_SHOWNOACTIVATE);
			report(name, IsWindowVisible(hLastWindow) ? "1" : "0");
		}
		else if (name == "showvia")
		{
			typedef BOOL (WINAPI *ShowWindowPtr)(HWND, int);
			ShowWindowPtr pfnShow = FunctionCast<ShowWindowPtr>(lookUp(moduleNamed("user32"), "ShowWindow"));
			if (pfnShow)
				pfnShow(hLastWindow, SW_SHOWNOACTIVATE);
			report(name, IsWindowVisible(hLastWindow) ? "1" : "0");
		}
		else if (name == "showunseen")
		{
			SetWindowPos(hLastWindow, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
			report(name, IsWindowVisible(hLastWindow) ? "1" : "0");
		}
		else if (name == "startupinfo")
		{
			STARTUPINFOA si;
			GetStartupInfoA(&si);
			report(name, std::to_string(si.dwFlags));
		}
		else if (name == "spawn" || name == "spawnvia" || name == "spawnexe" || name == "startexe")
		{
			char szSelf[MAX_PATH] = "";
			GetModuleFileNameA(NULL, szSelf, sizeof(szSelf));
			const std::string program = name == "spawn" || name == "spawnvia" ? szSelf : argument;
			const bool bWait = name != "startexe";
			std::string commandLine = "\"" + program + "\"";
			for (int j = i + 1; j < argc; j++)
				commandLine += " \"" + std::string(argv[j]) + "\"";

			STARTUPINFOA si;
			PROCESS_INFORMATION pi;
			memset(&si, 0, sizeof(si));
			si.cb = sizeof(si);
			typedef BOOL (WINAPI *CreateProcessPtr)(LPCSTR, LPSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCSTR, LPSTARTUPINFOA, LPPROCESS_INFORMATION);
			CreateProcessPtr pfnCreateProcess = name == "spawnvia" ? FunctionCast<CreateProcessPtr>(lookUp(moduleNamed("kernel32"), "CreateProcessA")) : CreateProcessA;
			const BOOL bStarted = pfnCreateProcess && pfnCreateProcess(program.c_str(), &commandLine[0], NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
			report(name, bStarted ? "1" : "0");
			if (bStarted)
			{
				if (bWait)
					WaitForSingleObject(pi.hProcess, INFINITE);
				CloseHandle(pi.hThread);
				CloseHandle(pi.hProcess);
			}
			break;
		}
		else if (name == "readatexit")
			ArmExitReader(readFileForExit, argument.c_str());
		else if (name == "closeatexit")
			ArmExitCloser(SFileCloseArchive, SFileOpenArchive, hLastMPQ, argument.c_str());
		else if (name == "exit")
		{
			report("exiting", "1");
			ExitProcess(0);
		}
		else if (name == "writableexec")
			report("writableexec", std::to_string(countWritableExecutableMemory()));
		else if (name == "sleep")
			Sleep(atoi(argument.c_str()));
		else if (name == "waitfor")
		{
			for (const DWORD dwStart = GetTickCount(); GetFileAttributesA(argument.c_str()) == INVALID_FILE_ATTRIBUTES && GetTickCount() - dwStart < 30000;)
				Sleep(50);
		}
		else if (name == "crash")
		{
			report("crashing", "1");
			// Address 0 can't be relied on to fail: Wine can leave it writable
			int* volatile lpNoAccess = (int*)VirtualAlloc(NULL, 4096, MEM_COMMIT, PAGE_NOACCESS);
			*lpNoAccess = 1;
		}
		else if (name == "cwd")
		{
			char szDirectory[MAX_PATH] = "";
			GetCurrentDirectoryA(sizeof(szDirectory), szDirectory);
			report("cwd", szDirectory);
		}
		else
			report("unknown", command);
	}

	report("finished", "1");
	return 0;
}
