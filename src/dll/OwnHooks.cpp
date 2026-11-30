/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// OwnHooks.cpp : The one list of the game's functions MPQDraft hooks itself, and when

#include "dll/GameState.h"

/*
	Each of MPQDraft's own hooks is found in three ways: import tables get it in place of the real function (AddOwnHooks), GetProcAddress gives it for the real function (FindOwnHook), and it's at the bottom of a function's chain when a plugin hooks that function (FindOwnHook, for the chain). All three go by this table, so they can't disagree on which functions are hooked, or when.

	They're matched by the real function's address, as the plugins' hooks are, rather than by name or ordinal: GetProcAddress then finds a hook as the real GetProcAddress finds the real function, by name in its own case or by ordinal.
*/

KERNELFUNCTIONS g_kernel;

// The real function, or NULL where the process hasn't got it
typedef FARPROC (*REALFUNCTIONPTR)();

struct OWNHOOK
{
	LPCSTR lpszName;			// For the debug log
	HMODULE *lphExporter;		// The DLL it's in
	REALFUNCTIONPTR pfnReal;
	FARPROC pfnHook;
	OWNHOOKKIND kind;
};

#define KERNEL32_HOOK(name, kind) { #name, &hKernel32, []() { return g_kernel.name; }, FunctionCast<FARPROC>(Patch##name), kind }
#define STORM_HOOK(name, kind) { "SFile" #name, &g_storm.hStormDLL, []() { return FunctionCast<FARPROC>(g_storm.SFile##name); }, FunctionCast<FARPROC>(Patch##name), kind }
#define USER32_HOOK(name) { #name, &hUser32, []() { return fn##name; }, FunctionCast<FARPROC>(Patch##name), OWNHOOK_WINDOWS }

static const OWNHOOK ownHooks[] =
{
	// Every process of the game: a DLL it loads is patched, GetProcAddress gives our hooks, and we're told when it ends
	KERNEL32_HOOK(LoadLibraryA, OWNHOOK_ALWAYS),
	KERNEL32_HOOK(LoadLibraryW, OWNHOOK_ALWAYS),
	KERNEL32_HOOK(LoadLibraryExA, OWNHOOK_ALWAYS),
	KERNEL32_HOOK(LoadLibraryExW, OWNHOOK_ALWAYS),
	KERNEL32_HOOK(GetProcAddress, OWNHOOK_ALWAYS),
	KERNEL32_HOOK(ExitProcess, OWNHOOK_ALWAYS),
	// So that MPQDraft goes on into the processes the game starts
	KERNEL32_HOOK(CreateProcessA, OWNHOOK_SPAWNING),

	// The functions that open archives. The last two aren't in every Storm. Their hooks only redirect with extended redirection.
	STORM_HOOK(OpenArchive, OWNHOOK_STORM),
	STORM_HOOK(CloseArchive, OWNHOOK_STORM),
	STORM_HOOK(OpenPathAsArchive, OWNHOOK_STORM),
	STORM_HOOK(OpenFileAsArchive, OWNHOOK_STORM),
	// Extended redirection. The last two aren't in every Storm.
	STORM_HOOK(OpenFileEx, OWNHOOK_REDIRECT),
	STORM_HOOK(LoadFileEx, OWNHOOK_REDIRECT),
	STORM_HOOK(LoadFileEx2, OWNHOOK_REDIRECT),

	// The functions that show windows, to tell plugins of the game's first
	USER32_HOOK(CreateWindowExA),
	USER32_HOOK(CreateWindowExW),
	USER32_HOOK(ShowWindow),
};

static_assert(sizeof(ownHooks) / sizeof(ownHooks[0]) <= MAX_IMPORT_HOOKS, "An IMPORTHOOKLIST has to have room for every hook");

// Whether the hooks of a kind are on. A plugin's chain always goes through our hooks on the functions that show windows, which do nothing until a plugin wants the game's window, as a plugin may hook them before that's known.
static BOOL IsOn(IN OWNHOOKKIND kind, IN BOOL bForPluginChain)
{
	switch (kind)
	{
		case OWNHOOK_ALWAYS:
			return TRUE;
		case OWNHOOK_SPAWNING:
			return !g_patch.bNoSpawning;
		case OWNHOOK_STORM:
			return g_storm.bWatchStorm;
		case OWNHOOK_REDIRECT:
			return g_storm.bWatchStorm && g_patch.bRedirectReads;
		case OWNHOOK_WINDOWS:
			return bForPluginChain ? FindWindowFunctions() : bWatchWindows;
	}
	return FALSE;
}

BOOL FindKernelFunctions()
{
	hKernel32 = GetModuleHandleA("Kernel32");
	QDebugWriteEntry("FindKernelFunctions : GetModuleHandle returned %p", hKernel32);
	if (!hKernel32)
		return FALSE;

	g_kernel.LoadLibraryA = GetProcAddress(hKernel32, "LoadLibraryA");
	g_kernel.LoadLibraryW = GetProcAddress(hKernel32, "LoadLibraryW");
	g_kernel.LoadLibraryExA = GetProcAddress(hKernel32, "LoadLibraryExA");
	g_kernel.LoadLibraryExW = GetProcAddress(hKernel32, "LoadLibraryExW");
	g_kernel.GetProcAddress = GetProcAddress(hKernel32, "GetProcAddress");
	g_kernel.ExitProcess = GetProcAddress(hKernel32, "ExitProcess");
	g_kernel.CreateProcessA = GetProcAddress(hKernel32, "CreateProcessA");
	return g_kernel.LoadLibraryA && g_kernel.LoadLibraryW && g_kernel.LoadLibraryExA && g_kernel.LoadLibraryExW
		&& g_kernel.GetProcAddress && g_kernel.ExitProcess && g_kernel.CreateProcessA;
}

void AddOwnHooks(IN OUT IMPORTHOOKLIST &list, IN BOOL bWindowsOnly)
{
	for (const OWNHOOK &hook : ownHooks)
	{
		if ((!bWindowsOnly || hook.kind == OWNHOOK_WINDOWS) && IsOn(hook.kind, FALSE))
			// One the process hasn't got is left out
			AddImportHook(list, *hook.lphExporter, hook.lpszName, hook.pfnReal(), hook.pfnHook);
	}
}

FARPROC FindOwnHook(IN FARPROC pfnReal, IN BOOL bForPluginChain)
{
	if (!pfnReal)
		return NULL;

	for (const OWNHOOK &hook : ownHooks)
	{
		if (IsOn(hook.kind, bForPluginChain) && hook.pfnReal() == pfnReal)
			return hook.pfnHook;
	}
	return NULL;
}
