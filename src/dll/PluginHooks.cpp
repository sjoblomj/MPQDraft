/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginHooks.cpp : The functions new-style plugins hook with MPQDRAFTSERVER2::HookFunction

#include "dll/GameState.h"

PLUGINHOOKTABLE g_hooks;

/*
	The hooks plugins make through their servers, with MPQDRAFTSERVER2::HookFunction.

	For each function hooked there's a chain: the hooks, in the order they were made, each calling the one before it, and below the first, our own hook for that function if we have one, or else the real function. An import table gets the last hook, the top of the chain, except in a plugin's own DLL, which gets what that plugin's hook was told to call, so that a plugin's own calls don't come back to its hook. Hooks are never removed, so what a hook calls never changes.

	Import tables are matched by value, as ours are: an entry that holds any function of a chain is that chain's. That's why a hook can only be on one function. It also means the order things are patched in doesn't matter. PatchModuleFunctions puts our hooks in place of the real functions, and ApplyPluginHooks then puts the plugins' in place of ours, in every module in the process, whichever of them it's been through before.

	The table only grows, and an entry is complete before the count that covers it is raised, so it's read without a lock: from GetProcAddress, and when the game loads a DLL, either of which may happen in a DllMain, under the loader lock. g_csHookLock is only held while a hook is added. Adding one bumps nHookVersion, and ApplyPluginHooks starts over if that changes under it, as it may have put back an older hook over the new one.
*/


// The hook we have on a function ourselves, or NULL, as PatchModuleFunctions puts them in import tables. The functions that show windows are the exception: they're only hooked there if a plugin wants to be told of the game's window, which isn't known until every plugin has loaded, and a plugin may make its hook before that. So their chains always go through ours, which do nothing until then.
static FARPROC OwnHookFor(IN FARPROC pfnReal)
{
	if (hKernel32)
	{
		if (pfnReal == GetProcAddress(hKernel32, "LoadLibraryA"))
			return FunctionCast<FARPROC>(PatchLoadLibraryA);
		if (pfnReal == GetProcAddress(hKernel32, "LoadLibraryW"))
			return FunctionCast<FARPROC>(PatchLoadLibraryW);
		if (pfnReal == GetProcAddress(hKernel32, "LoadLibraryExA"))
			return FunctionCast<FARPROC>(PatchLoadLibraryExA);
		if (pfnReal == GetProcAddress(hKernel32, "LoadLibraryExW"))
			return FunctionCast<FARPROC>(PatchLoadLibraryExW);
		if (pfnReal == GetProcAddress(hKernel32, "GetProcAddress"))
			return FunctionCast<FARPROC>(PatchGetProcAddress);
		if (pfnReal == GetProcAddress(hKernel32, "ExitProcess"))
			return FunctionCast<FARPROC>(PatchExitProcess);
		if (pfnReal == GetProcAddress(hKernel32, "CreateProcessA") && !g_patch.bNoSpawning)
			return FunctionCast<FARPROC>(PatchCreateProcessA);
	}

	if (g_storm.bWatchStorm)
	{
		if (pfnReal == FunctionCast<FARPROC>(g_storm.SFileOpenArchive))
			return FunctionCast<FARPROC>(PatchOpenArchive);
		if (pfnReal == FunctionCast<FARPROC>(g_storm.SFileCloseArchive))
			return FunctionCast<FARPROC>(PatchCloseArchive);
		if (g_patch.bRedirectReads)
		{
			if (pfnReal == FunctionCast<FARPROC>(g_storm.SFileOpenFileEx))
				return FunctionCast<FARPROC>(PatchOpenFileEx);
			if (g_storm.SFileLoadFileEx && pfnReal == FunctionCast<FARPROC>(g_storm.SFileLoadFileEx))
				return FunctionCast<FARPROC>(PatchLoadFileEx);
			if (g_storm.SFileLoadFileEx2 && pfnReal == FunctionCast<FARPROC>(g_storm.SFileLoadFileEx2))
				return FunctionCast<FARPROC>(PatchLoadFileEx2);
		}
		if (g_storm.SFileOpenPathAsArchive && pfnReal == FunctionCast<FARPROC>(g_storm.SFileOpenPathAsArchive))
			return FunctionCast<FARPROC>(PatchOpenPathAsArchive);
		if (g_storm.SFileOpenFileAsArchive && pfnReal == FunctionCast<FARPROC>(g_storm.SFileOpenFileAsArchive))
			return FunctionCast<FARPROC>(PatchOpenFileAsArchive);
	}

	if (FindWindowFunctions())
	{
		if (pfnReal == fnCreateWindowExA)
			return FunctionCast<FARPROC>(PatchCreateWindowExA);
		if (pfnReal == fnCreateWindowExW)
			return FunctionCast<FARPROC>(PatchCreateWindowExW);
		if (pfnReal == fnShowWindow)
			return FunctionCast<FARPROC>(PatchShowWindow);
	}

	return NULL;
}

// Whether the function is the real one, our hook, or one of the plugins' hooks
static BOOL IsInHookChain(IN const HOOKEDFUNCTION &function, IN FARPROC pfn)
{
	if (pfn == function.pfnReal || pfn == function.pfnBase)
		return TRUE;

	const LONG nHooks = function.nHooks;
	for (LONG i = 0; i < nHooks; i++)
	{
		if (pfn == function.hooks[i].pfnHook)
			return TRUE;
	}
	return FALSE;
}

// What a module should have for the function in its import table, and get from GetProcAddress
static FARPROC HookForModule(IN const HOOKEDFUNCTION &function, IN HMODULE hModule)
{
	const LONG nHooks = function.nHooks;
	for (LONG i = 0; i < nHooks; i++)
	{
		const DWORD iPlugin = function.hooks[i].iPlugin;
		if (hModule && iPlugin < MAX_MPQDRAFT_PLUGINS && g_plugins.hPluginModules[iPlugin] == hModule)
			return function.hooks[i].pfnOriginal;
	}
	return nHooks ? function.hooks[nHooks - 1].pfnHook : function.pfnBase;
}

FARPROC FindPluginHook(IN HMODULE hExporter, IN FARPROC pfnReal, IN void *lpCaller)
{
	const LONG nFunctions = g_hooks.nHookedFunctions;
	for (LONG i = 0; i < nFunctions; i++)
	{
		const HOOKEDFUNCTION &function = g_hooks.hookedFunctions[i];
		if (function.hExporter != hExporter || function.pfnReal != pfnReal)
			continue;

		MEMORY_BASIC_INFORMATION mbi;
		HMODULE hCaller = lpCaller && VirtualQuery(lpCaller, &mbi, sizeof(mbi)) ? (HMODULE)mbi.AllocationBase : NULL;
		return HookForModule(function, hCaller);
	}
	return NULL;
}

// What ApplyPluginHooksToModule's visitor works with
struct PLUGINHOOKWALK
{
	HMODULE hModule;	// The module whose import table it is
	LONG nFunctions;	// How many of hookedFunctions to go by
};

// Most DLLs a module imports have no hooked functions
static BOOL PluginHooksWantModule(IN void *lpContext, IN HMODULE hExporter)
{
	const PLUGINHOOKWALK &walk = *(const PLUGINHOOKWALK *)lpContext;
	for (LONG i = 0; i < walk.nFunctions; i++)
	{
		if (hExporter && g_hooks.hookedFunctions[i].hExporter == hExporter)
			return TRUE;
	}
	return FALSE;
}

static BOOL PluginHooksReplace(IN void *lpContext, IN HMODULE hExporter, IN FARPROC pfnCurrent, OUT FARPROC *lppfnNew)
{
	const PLUGINHOOKWALK &walk = *(const PLUGINHOOKWALK *)lpContext;
	for (LONG i = 0; i < walk.nFunctions; i++)
	{
		const HOOKEDFUNCTION &function = g_hooks.hookedFunctions[i];
		if (function.hExporter != hExporter || !IsInHookChain(function, pfnCurrent))
			continue;

		*lppfnNew = HookForModule(function, walk.hModule);
		return TRUE;
	}
	return FALSE;
}

// Puts the hooks into one module's import table
static void ApplyPluginHooksToModule(IN HMODULE hModule)
{
	PLUGINHOOKWALK walk = { hModule, g_hooks.nHookedFunctions };
	const IMPORTVISITOR visitor = { PluginHooksWantModule, PluginHooksReplace, &walk };
	PatchImportTable(hModule, &visitor);
}

void ApplyPluginHooks()
{
	if (!g_hooks.nHookedFunctions)
		return;

	// Our own calls aren't hooked
	HMODULE hThisDLL = NULL;
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&ApplyPluginHooks, &hThisDLL);

	for (int nTries = 0; nTries < 8; nTries++)
	{
		const LONG nVersion = g_hooks.nHookVersion;

		// The list of modules can't always be had while one is being loaded or unloaded on another thread
		HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
		if (hSnapshot == INVALID_HANDLE_VALUE)
		{
			Sleep(1);
			continue;
		}

		MODULEENTRY32W module;
		module.dwSize = sizeof(module);
		for (BOOL bMore = Module32FirstW(hSnapshot, &module); bMore; bMore = Module32NextW(hSnapshot, &module))
		{
			if (module.hModule != hThisDLL)
				ApplyPluginHooksToModule(module.hModule);
		}
		CloseHandle(hSnapshot);

		if (nVersion == g_hooks.nHookVersion)
			return;
	}
}

// Whether the function is GetProcAddress, from kernel32 or, where it has one, KernelBase
static BOOL IsGetProcAddress(IN FARPROC pfn)
{
	static const char *const lpszExporters[] = {"kernel32.dll", "KernelBase.dll"};
	for (size_t i = 0; i < sizeof(lpszExporters) / sizeof(lpszExporters[0]); i++)
	{
		HMODULE hModule = GetModuleHandleA(lpszExporters[i]);
		if (hModule && pfn == GetProcAddress(hModule, "GetProcAddress"))
			return TRUE;
	}
	return FALSE;
}

BOOL WINAPI Server2HookFunction(IN const MPQDRAFTSERVER2 *lpServer, IN LPCSTR lpszModule, IN LPCSTR lpszFunction, IN FARPROC pfnHook, OUT FARPROC *lppfnOriginal)
{
	const PLUGINSERVER2ENTRY *lpEntry = FindServer2(lpServer);
	if (!lpEntry || !lpszModule || !lpszFunction || !pfnHook || !lppfnOriginal)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	HMODULE hExporter = GetModuleHandleA(lpszModule);
	// "Storm.dll" names Storm by whichever name the game has it, as plugins can't tell which MPQDraft found
	for (DWORD iName = 0; !hExporter && !lstrcmpiA(lpszModule, "Storm.dll") && lpszStormNames[iName]; iName++)
		hExporter = GetModuleHandleA(lpszStormNames[iName]);
	if (!hExporter)
	{
		SetLastError(ERROR_MOD_NOT_FOUND);
		return FALSE;
	}

	FARPROC pfnReal = GetProcAddress(hExporter, lpszFunction);
	if (!pfnReal)
	{
		SetLastError(ERROR_PROC_NOT_FOUND);
		return FALSE;
	}

	// We answer GetProcAddress for the hooks by the module that calls it, which a plugin's hook on it would hide: the lookups it passes on would be answered as the plugin's own. A plugin hooks the functions it wants instead, which covers them being looked up.
	if (IsGetProcAddress(pfnReal))
	{
		SetLastError(ERROR_NOT_SUPPORTED);
		return FALSE;
	}

	// The servers are in the order of the plugins
	const DWORD iPlugin = (DWORD)(lpEntry - g_plugins.PluginServers2);
	DWORD dwError = ERROR_SUCCESS;

	EnterCriticalSection(&g_csHookLock);

	HOOKEDFUNCTION *lpFunction = NULL;
	for (LONG i = 0; i < g_hooks.nHookedFunctions; i++)
	{
		HOOKEDFUNCTION &function = g_hooks.hookedFunctions[i];
		const BOOL bThisOne = function.hExporter == hExporter && function.pfnReal == pfnReal;
		if (bThisOne)
			lpFunction = &function;

		for (LONG iHook = 0; iHook < function.nHooks; iHook++)
		{
			if (bThisOne && function.hooks[iHook].iPlugin == iPlugin)
				dwError = ERROR_ALREADY_EXISTS;
			// Import tables are matched by value, so a hook in two chains couldn't be told apart
			else if (function.hooks[iHook].pfnHook == pfnHook && !dwError)
				dwError = ERROR_INVALID_PARAMETER;
		}
	}

	if (!dwError && !lpFunction && g_hooks.nHookedFunctions >= MAX_HOOKED_FUNCTIONS)
		dwError = ERROR_NOT_ENOUGH_MEMORY;

	if (!dwError)
	{
		const BOOL bNew = !lpFunction;
		if (bNew)
		{
			lpFunction = &g_hooks.hookedFunctions[g_hooks.nHookedFunctions];
			lpFunction->hExporter = hExporter;
			lpFunction->pfnReal = pfnReal;
			FARPROC pfnOwn = OwnHookFor(pfnReal);
			lpFunction->pfnBase = pfnOwn ? pfnOwn : pfnReal;
			lpFunction->nHooks = 0;
		}

		PLUGINHOOK &hook = lpFunction->hooks[lpFunction->nHooks];
		hook.iPlugin = iPlugin;
		hook.pfnHook = pfnHook;
		hook.pfnOriginal = lpFunction->nHooks ? lpFunction->hooks[lpFunction->nHooks - 1].pfnHook : lpFunction->pfnBase;

		// Before the hook can be called
		*lppfnOriginal = hook.pfnOriginal;

		InterlockedIncrement(&lpFunction->nHooks);
		if (bNew)
			InterlockedIncrement(&g_hooks.nHookedFunctions);
		InterlockedIncrement(&g_hooks.nHookVersion);

		QDebugWriteEntry("Server2HookFunction : Plugin slot %lu hooked %p in module %p with %p, above %p", iPlugin, pfnReal, hExporter, pfnHook, hook.pfnOriginal);
		ApplyPluginHooks();
	}

	LeaveCriticalSection(&g_csHookLock);

	SetLastError(dwError);
	return dwError == ERROR_SUCCESS;
}
