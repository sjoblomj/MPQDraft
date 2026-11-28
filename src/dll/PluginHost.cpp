/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginHost.cpp : Loading the plugins in the game, their servers, the interfaces they provide
// each other, and their settings

#include "dll/GameState.h"

// Plugin-related variables
CPluginServer PluginServer; // Constant

PLUGINSERVER2ENTRY PluginServers2[MAX_MPQDRAFT_PLUGINS]; // Set up by LoadPlugins, then constant

// Only servers MPQDraft gave out are accepted. Returns NULL for any other.
const PLUGINSERVER2ENTRY *FindServer2(IN const MPQDRAFTSERVER2 *lpServer)
{
	for (DWORD i = 0; i < MAX_MPQDRAFT_PLUGINS; i++)
	{
		if (lpServer == &PluginServers2[i].server)
			return &PluginServers2[i];
	}
	return NULL;
}

static BOOL WINAPI Server2GetPluginModule(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwModuleID, OUT LPSTR lpszFileName, IN DWORD nBufferSize)
{
	const PLUGINSERVER2ENTRY *lpEntry = FindServer2(lpServer);

	char szFileName[MPQDRAFT_MAX_PATH] = "";
	if (!lpEntry || !lpszFileName || !PluginServer.GetPluginModule(lpEntry->dwComponentID, dwModuleID, szFileName))
		return FALSE;

	// New-style plugins use UTF-8
	const std::string fileName = ansiToUtf8(szFileName);
	if (fileName.length() >= nBufferSize)
		return FALSE;

	memcpy(lpszFileName, fileName.c_str(), fileName.length() + 1);
	return TRUE;
}

// The number of plugins, the plugins, and their DLL handles
DWORD nNumPlugins = 0; // Constant
CPlugin *pPlugins[MAX_MPQDRAFT_PLUGINS]; // Constant

// The hooks plugins make through their servers, which are further down. How many functions are hooked, the hook that the module that called GetProcAddress from lpCaller should get for a function, or NULL if it isn't hooked, and putting the hooks into the import tables of every module.
volatile LONG nHookedFunctions = 0;

#if defined(__GNUC__) && defined(__i386__)
EXCEPTION_DISPOSITION __cdecl PluginCallHandler(IN EXCEPTION_RECORD *lpRecord, IN void *lpFrame, IN CONTEXT *lpContext, IN void * /*lpDispatcherContext*/)
{
	// Called again when the stack is unwound past the call, which isn't a crash
	if (lpRecord->ExceptionFlags & (EXCEPTION_UNWINDING | EXCEPTION_EXIT_UNWIND))
		return ExceptionContinueSearch;

	// Only the first crash is reported: if reporting it crashes too, we get here again, and the game just ends
	static LONG nReporting = 0;
	if (!InterlockedExchange(&nReporting, 1))
	{
		const PLUGINCALLFRAME *lpCall = (const PLUGINCALLFRAME *)lpFrame;
		ReportPluginCrash(lpCall->iPlugin, lpCall->lpszCall, lpRecord, lpContext);
	}

	// With the exception as the exit code, as Windows does for a crash
	TerminateProcess(GetCurrentProcess(), lpRecord->ExceptionCode);
	return ExceptionContinueSearch;
}
#endif

HMODULE hPluginModules[MAX_MPQDRAFT_PLUGINS]; // Constant

static std::string &gameName = *new std::string, &targetPath = *new std::string, &gameVersion = *new std::string, &parentPath = *new std::string;
std::vector<PLUGINTEXT> &pluginTexts = *new std::vector<PLUGINTEXT>;
static std::vector<MPQDRAFTPLUGININFO2> &pluginInfos = *new std::vector<MPQDRAFTPLUGININFO2>;

// Describes each plugin among the modules from its description resource, which doesn't run it, in the language plugins are told there, where the plugin has it in that. Old-style plugins have none, so theirs are empty.
void DescribePlugins(IN const MPQDRAFTPLUGINMODULE *lpModules, IN DWORD nModules, IN DWORD dwWhere, OUT std::vector<PLUGINTEXT> &texts)
{
	for (DWORD iModule = 0; iModule < nModules; iModule++)
	{
		if (!lpModules[iModule].bExecute)
			continue;

		PLUGINTEXT text;
		bool bFound = false;
		std::string descriptionText, error;
		PluginDescription description;
		if (ReadPluginDescriptionText(lpModules[iModule].szModuleFileName, bFound, descriptionText) && bFound
			&& ParsePluginDescription(descriptionText, GetMPQDraftVersion(), description, error))
		{
			description = LocalizePluginDescription(description, GetPluginLanguage(dwWhere));
			text.id = description.id;
			text.name = description.name;
			text.version = description.version;
			text.settings = description.settings;
		}
		texts.push_back(text);
	}
}

// Finds out what new-style plugins are told they're used with, before any plugin runs. Plugins are described from their description resources, which doesn't run them. Old-style plugins have none, so they're only known by their place in the list.
static void DescribeGame(IN const MPQDRAFTPLUGINMODULE *lpModules, IN DWORD nModules)
{
	char szProgram[MPQDRAFT_MAX_PATH] = "";
	GetModuleFileNameA(NULL, szProgram, sizeof(szProgram));
	szProgram[sizeof(szProgram) - 1] = '\0';
	targetPath = ansiToUtf8(szProgram);
	gameName = gameForProgram(szProgram);
	gameVersion = getProgramVersion(szProgram);
	parentPath = ansiToUtf8(szParentPath);

	DescribePlugins(lpModules, nModules, MPQDRAFT_HOST_GAME, pluginTexts);

	for (size_t i = 0; i < pluginTexts.size(); i++)
	{
		MPQDRAFTPLUGININFO2 info = { pluginTexts[i].id.c_str(), pluginTexts[i].name.c_str(), pluginTexts[i].version.c_str() };
		pluginInfos.push_back(info);
	}

	QDebugWriteEntry("DescribeGame : Game \"%s\", version \"%s\", %d plugins", gameName.c_str(), gameVersion.c_str(), (int)pluginInfos.size());
}

/*
	The interfaces plugins provide for each other, with MPQDRAFTSERVER2::ProvideInterface, and get with GetPluginInterface. We only keep the pointers, by the plugin's place in the list and the version it gave.

	As with the hooks, a plugin's list only grows, and an entry is complete before the count that covers it is raised, so it's read without a lock: a plugin may ask from one of its hooks, which may be called under the loader lock. g_csDataLock is only held while an interface is added.
*/
#define MAX_PLUGIN_INTERFACES 32

struct PLUGININTERFACE
{
	DWORD dwVersion;
	void *lpInterface;
};

struct PLUGININTERFACES
{
	PLUGININTERFACE interfaces[MAX_PLUGIN_INTERFACES];
	volatile LONG nInterfaces;
};

static PLUGININTERFACES pluginInterfaces[MAX_MPQDRAFT_PLUGINS];

// The interface a plugin has provided in that version, or NULL
static void *FindPluginInterface(IN const PLUGININTERFACES &provided, IN DWORD dwVersion)
{
	const LONG nInterfaces = provided.nInterfaces;
	for (LONG i = 0; i < nInterfaces; i++)
	{
		if (provided.interfaces[i].dwVersion == dwVersion)
			return provided.interfaces[i].lpInterface;
	}
	return NULL;
}

static BOOL WINAPI Server2ProvideInterface(IN const MPQDRAFTSERVER2 *lpServer, IN DWORD dwVersion, IN void *lpInterface)
{
	const PLUGINSERVER2ENTRY *lpEntry = FindServer2(lpServer);
	if (!lpEntry || !lpInterface)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	// The servers are in the order of the plugins
	const DWORD iPlugin = (DWORD)(lpEntry - PluginServers2);
	PLUGININTERFACES &provided = pluginInterfaces[iPlugin];
	DWORD dwError = ERROR_SUCCESS;

	EnterCriticalSection(&g_csDataLock);

	if (FindPluginInterface(provided, dwVersion))
		dwError = ERROR_ALREADY_EXISTS;
	else if (provided.nInterfaces >= MAX_PLUGIN_INTERFACES)
		dwError = ERROR_NOT_ENOUGH_MEMORY;
	else
	{
		PLUGININTERFACE &added = provided.interfaces[provided.nInterfaces];
		added.dwVersion = dwVersion;
		added.lpInterface = lpInterface;
		// Only now can it be found
		InterlockedIncrement(&provided.nInterfaces);
	}

	LeaveCriticalSection(&g_csDataLock);

	QDebugWriteEntry("Server2ProvideInterface : Plugin slot %lu, version %lu, interface %p, error %lu", iPlugin, dwVersion, lpInterface, dwError);

	SetLastError(dwError);
	return dwError == ERROR_SUCCESS;
}

static void *WINAPI Server2GetPluginInterface(IN const MPQDRAFTSERVER2 *lpServer, IN LPCSTR lpszPluginID, IN DWORD dwVersion)
{
	if (!FindServer2(lpServer) || !lpszPluginID)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return NULL;
	}

	// Old-style plugins have no ID here, and no server to provide anything with
	for (size_t iPlugin = 0; iPlugin < pluginTexts.size() && iPlugin < MAX_MPQDRAFT_PLUGINS; iPlugin++)
	{
		if (pluginTexts[iPlugin].id.empty() || pluginTexts[iPlugin].id != lpszPluginID)
			continue;

		void *lpInterface = FindPluginInterface(pluginInterfaces[iPlugin], dwVersion);
		if (!lpInterface)
			SetLastError(ERROR_NOT_FOUND);
		return lpInterface;
	}

	SetLastError(ERROR_MOD_NOT_FOUND);
	return NULL;
}

static PLUGINSETTINGS *const PluginSettings2 = new PLUGINSETTINGS[MAX_MPQDRAFT_PLUGINS];

// Reads a whole file, or returns an empty string
static std::string ReadWholeFile(IN LPCSTR lpszPath)
{
	std::string text;
	HANDLE hFile = CreateFileA(lpszPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE)
		return text;

	char buffer[4096];
	DWORD nRead = 0;
	while (ReadFile(hFile, buffer, sizeof(buffer), &nRead, NULL) && nRead)
		text.append(buffer, nRead);
	CloseHandle(hFile);
	return text;
}

// Finds the values of a plugin's settings from the modules MPQDraft gave it, as PluginSettings.h describes. Settings without one get their defaults.
void FindPluginSettings(IN CPluginServer &server, IN DWORD dwComponentID, IN const std::vector<PluginSetting> &declared, OUT PLUGINSETTINGS &found)
{
	char szFileName[MPQDRAFT_MAX_PATH] = "";
	std::map<std::string, std::string> given;
	if (server.GetPluginModule(dwComponentID, SETTINGS_VALUES_MODULE_ID, szFileName))
		given = ParseSettingValues(ReadWholeFile(szFileName));

	for (size_t i = 0; i < declared.size(); i++)
	{
		std::string value = declared[i].defaultValue;
		if (declared[i].type == PluginSetting::File)
		{
			value.clear();
			if (server.GetPluginModule(dwComponentID, settingFileModuleID((uint32_t)i), szFileName))
				value = ansiToUtf8(szFileName);
		}
		else if (given.count(declared[i].name))
			value = given[declared[i].name];
		found.values.push_back(std::make_pair(declared[i].name, value));
	}

	for (size_t i = 0; i < found.values.size(); i++)
	{
		MPQDRAFTSETTING2 setting = { found.values[i].first.c_str(), found.values[i].second.c_str() };
		found.settings.push_back(setting);
	}
}

// Whether a debugger is attached to this process
static bool IsBeingDebugged()
{
	BOOL bRemote = FALSE;
	return IsDebuggerPresent() || (CheckRemoteDebuggerPresent(GetCurrentProcess(), &bRemote) && bRemote);
}

// For plugin authors, with MPQD_WAIT_FOR_DEBUGGER: waits for a debugger to attach to this process, for as long as it takes, and then stops in it, on the thread that's about to load the plugins. From there the author can set breakpoints in a plugin before any of it has run.
static void WaitForDebugger()
{
	QDebugWriteEntry("WaitForDebugger : Waiting for a debugger to attach to process %lu", GetCurrentProcessId());
	while (!IsBeingDebugged())
		Sleep(100);

	QDebugWriteEntry("WaitForDebugger : A debugger has attached");
	// Our own breakpoint rather than DebugBreak's, so that the debugger stops here and not inside Windows
#ifdef _MSC_VER
	__debugbreak();
#else
	__asm__ __volatile__("int3");
#endif
}

// Loads and initializes the plugins. lpbStoppedByPlugin is set if a new-style plugin's InitializePlugin failed, which means the plugin wants the game stopped, and has told the user why.
BOOL LoadPlugins(OUT BOOL *lpbStoppedByPlugin)
{
	*lpbStoppedByPlugin = FALSE;

	QDebugWriteEntry("LoadPlugins()");

	// New-style plugins are told the language MPQDraft was shown in, or else Windows'
	char szLanguage[sizeof(lpPatchContext->szLanguage)];
	memcpy(szLanguage, lpPatchContext->szLanguage, sizeof(szLanguage));
	szLanguage[sizeof(szLanguage) - 1] = '\0';
	if (!SetPluginLanguage(szLanguage))
		SetPluginLanguage(NULL);

	// Plugins are treated exactly the same as any other auxilliary module, save that they're marked for execute. Only load modules having that flag
	MPQDRAFTPLUGINMODULE *lpModules = (MPQDRAFTPLUGINMODULE *)((LPBYTE)lpPatchContext + lpPatchContext->dwModulesOffset);
	DescribeGame(lpModules, lpPatchContext->nModules);

	// A plugin's author may want a debugger in place before any plugin is loaded
	if ((lpPatchContext->dwFlags & MPQD_WAIT_FOR_DEBUGGER) && !pluginTexts.empty())
		WaitForDebugger();

	for (DWORD iCurAuxModule = 0; iCurAuxModule < lpPatchContext->nModules; iCurAuxModule++)
	{
		QDebugWriteEntry("LoadPlugins : Module slot %lu, execute %d", iCurAuxModule, lpModules[iCurAuxModule].bExecute);

		if (lpModules[iCurAuxModule].bExecute)
		{
			// First of all, load the DLL containing the plugin. The DLLs it imports are looked for beside it first, as it may ship some of its own.
			HMODULE hDLLModule = LoadLibraryExA(lpModules[iCurAuxModule].szModuleFileName, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
			QDebugWriteEntry("LoadPlugins : LoadLibrary returned %p on \"%s\"", hDLLModule, lpModules[iCurAuxModule].szModuleFileName);

			if (!hDLLModule)
			{
				const DWORD dwError = GetLastError();
				pluginLoadError = describePluginLoadError(BaseName(lpModules[iCurAuxModule].szModuleFileName), "loaded", dwError, SystemMessage(dwError));
				return FALSE;
			}

			// Next, patch the modules to make sure that calls to Storm functions by plugins behave as expected based on the patch MPQs. Remember that we only patched modules imported by the host executable earlier, so we need to patch the modules manually.
			BOOL bRetVal = PatchModuleFunctions(hDLLModule);
			QDebugWriteEntry("LoadPlugins : PatchModuleFunctions returned %d", bRetVal);

			// Get the plugin, of either style. It's never freed, as plugins are never unloaded.
			PLUGINSERVER2ENTRY *lpServer2 = &PluginServers2[nNumPlugins];
			lpServer2->server.cbSize = sizeof(MPQDRAFTSERVER2);
			lpServer2->server.GetPluginModule = Server2GetPluginModule;
			lpServer2->server.GetOpenMPQs = Server2GetOpenMPQs;
			lpServer2->server.ReadMPQFile = Server2ReadMPQFile;
			lpServer2->server.Report = Server2Report;
			lpServer2->server.HookFunction = Server2HookFunction;
			lpServer2->server.ProvideInterface = Server2ProvideInterface;
			lpServer2->server.GetPluginInterface = Server2GetPluginInterface;
			lpServer2->server.lpszGame = gameName.c_str();
			lpServer2->server.lpszTargetPath = targetPath.c_str();
			lpServer2->server.lpszGameVersion = gameVersion.c_str();
			lpServer2->server.nProcessDepth = nProcessDepth;
			lpServer2->server.nEarlierGameProcesses = nEarlierTargets;
			lpServer2->server.lpszParentPath = parentPath.c_str();
			lpServer2->server.nPlugins = (DWORD)pluginInfos.size();
			lpServer2->server.cbPluginInfo = sizeof(MPQDRAFTPLUGININFO2);
			lpServer2->server.lpPlugins = pluginInfos.empty() ? NULL : &pluginInfos[0];
			PLUGINSETTINGS &settings = PluginSettings2[nNumPlugins];
			FindPluginSettings(PluginServer, lpModules[iCurAuxModule].dwComponentID, pluginTexts[nNumPlugins].settings, settings);
			lpServer2->server.nSettings = (DWORD)settings.settings.size();
			lpServer2->server.cbSetting = sizeof(MPQDRAFTSETTING2);
			lpServer2->server.lpSettings = settings.settings.empty() ? NULL : &settings.settings[0];
			lpServer2->dwComponentID = lpModules[iCurAuxModule].dwComponentID;
			// Set already, so that a plugin that crashes from here on can be named by its file
			hPluginModules[nNumPlugins] = hDLLModule;
			CPlugin *pPlugin = NULL;
			{
				CPluginCall call(nNumPlugins, HasNewStyleEntryPoint(hDLLModule) ? "GetMPQDraftPlugin2" : "GetMPQDraftPlugin");
				pPlugin = LoadPlugin(hDLLModule, MPQDRAFT_HOST_GAME, &PluginServer, &lpServer2->server);
			}
			QDebugWriteEntry("LoadPlugins : LoadPlugin returned %p, new style %d", pPlugin, pPlugin && pPlugin->IsNewStyle());

			if (!pPlugin)
			{
				pluginLoadError = describePluginLoadError(BaseName(lpModules[iCurAuxModule].szModuleFileName),
					"used: it isn't an MPQDraft plugin, or it's for a newer MPQDraft", 0, "");
				// Not unloaded, as with any plugin, as it may have hooked functions already
				hPluginModules[nNumPlugins] = NULL;
				return FALSE;
			}

			// Finally, initialize the plugin to allow it to do any patching of the host it needs to, then add it to our list of plugins
			{
				CPluginCall call(nNumPlugins, "InitializePlugin");
				bRetVal = pPlugin->Initialize();
			}
			QDebugWriteEntry("LoadPlugins : InitializePlugin returned %d", bRetVal);

			if (!bRetVal)
			{
				// A new-style plugin has told the user why itself. An old-style one has no way to.
				*lpbStoppedByPlugin = pPlugin->IsNewStyle();
				pluginLoadError = describePluginLoadError(BaseName(lpModules[iCurAuxModule].szModuleFileName), "started", 0, "");
				delete pPlugin;
				// Not unloaded, as with any plugin: the hooks it made stay in every import table, and a DLL
				// that calls a hooked function as the game exits would jump into memory that's gone
				hPluginModules[nNumPlugins] = NULL;
				return FALSE;
			}

			pPlugins[nNumPlugins] = pPlugin;

			nNumPlugins++;
		}
	}

	return TRUE;
}
