/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#ifdef _WIN32

#include "core/PluginLoader.h"
#include "common/FunctionCast.h"
#include "core/PatcherApi.h"
#include "core/PatcherLimits.h"
#include "version_rc.h"
#include "core/TextEncoding.h"
#include <string.h>

typedef BOOL (WINAPI *GetMPQDraftPlugin2Ptr)(IN const MPQDRAFTHOST2 *lpHost, OUT const MPQDRAFTPLUGIN2 **lppMPQDraftPlugin);

// Room for any name a plugin gives, which is cut off if longer
static const DWORD NAME_BUFFER_SIZE = 256;

// Room for any error message a plugin gives, which is cut off if longer
static const DWORD MESSAGE_BUFFER_SIZE = 1024;

/////////////////////////////////////////////////////////////////////////////
// Old style

class COldStylePlugin : public CPlugin
{
public:
	COldStylePlugin(IMPQDraftPlugin *pPlugin, DWORD dwWhere, IMPQDraftServer *lpServer)
		: m_pPlugin(pPlugin), m_lpServer(lpServer)
	{
		// In 2009, the game only called InitializePlugin, and nothing there needs the
		// number or name. A plugin could depend on being asked only outside the game.
		if (dwWhere == MPQDRAFT_HOST_GAME)
			return;

		DWORD dwID = 0;
		if (m_pPlugin->Identify(&dwID))
			m_dwID = dwID;

		// The plugin may fail without writing anything, or not end the name
		char szName[NAME_BUFFER_SIZE] = "";
		if (m_pPlugin->GetPluginName(szName, sizeof(szName)))
		{
			szName[sizeof(szName) - 1] = '\0';
			m_name = ansiToUtf8(szName);
		}
	}

	virtual bool IsNewStyle() const { return false; }

	virtual bool CanPatchExecutable(const std::string &exePath)
	{
		return m_pPlugin->CanPatchExecutable(exePath.c_str()) ? true : false;
	}

	virtual bool Configure(HWND hParentWnd)
	{
		return m_pPlugin->Configure(hParentWnd) ? true : false;
	}

	// Old-style plugins can only say whether they're ready
	virtual void CheckReady(const MPQDRAFTREADINESS2 *lpContext)
	{
		if (!m_pPlugin->ReadyForPatch())
			lpContext->Report(lpContext, MPQDRAFT_REPORT_ERROR,
				"The plugin isn't set up, or can't be used with what's selected. Try configuring it.");
	}

	virtual DWORD CountModules()
	{
		DWORD nModules = 0;
		return m_pPlugin->GetModules(NULL, &nModules) ? nModules : 0;
	}

	virtual bool GetModules(std::vector<MPQDRAFTPLUGINMODULE> &modules)
	{
		// A plugin that can't say how many it has would be missing its files in the game
		DWORD nPromised = 0;
		if (!m_pPlugin->GetModules(NULL, &nPromised))
			return false;
		if (nPromised == 0)
			return true;

		if (nPromised > MAX_AUXILIARY_MODULES)
			return false;

		// The interface doesn't tell plugins how much room there is. Always having room for the
		// most modules allowed gives a plugin that returns more than it promised the best chance
		// of being caught below, rather than overflowing the buffer.
		std::vector<MPQDRAFTPLUGINMODULE> buffer(MAX_AUXILIARY_MODULES);
		DWORD nReturned = nPromised;
		if (!m_pPlugin->GetModules(buffer.data(), &nReturned) || nReturned > nPromised)
			return false;

		// Only the plugin's own file is run in the game. The interface says plugins must leave bExecute FALSE, and one that doesn't set it would have a data file loaded as a plugin, which closes the game.
		for (DWORD i = 0; i < nReturned; i++)
		{
			buffer[i].dwComponentID = m_dwID;
			buffer[i].bExecute = FALSE;
			buffer[i].szModuleFileName[MPQDRAFT_MAX_PATH - 1] = '\0';
			modules.push_back(buffer[i]);
		}
		return true;
	}

	virtual std::string GetErrorMessage()
	{
		return std::string();
	}

	virtual bool Initialize()
	{
		return m_lpServer && m_pPlugin->InitializePlugin(m_lpServer) ? true : false;
	}

	// Some, such as ThunderGraft, don't survive TerminatePlugin
	virtual void OnGameExit()
	{
	}

	virtual void OnMPQChange(DWORD, const MPQDRAFTMPQINFO2 *)
	{
	}

	virtual bool WantsGameWindow() const
	{
		return false;
	}

	virtual void OnGameWindow(HWND)
	{
	}

	virtual bool HasPrepareGame() const
	{
		return false;
	}

	virtual bool PrepareGame(const MPQDRAFTLAUNCH2 *)
	{
		return true;
	}

private:
	IMPQDraftPlugin *m_pPlugin;
	IMPQDraftServer *m_lpServer;
};

/////////////////////////////////////////////////////////////////////////////
// New style

class CNewStylePlugin : public CPlugin
{
public:
	CNewStylePlugin(const MPQDRAFTPLUGIN2 &plugin, const MPQDRAFTSERVER2 *lpServer2)
		: m_plugin(plugin), m_lpServer2(lpServer2)
	{
	}

	virtual bool IsNewStyle() const { return true; }

	// Functions the plugin left out behave as the plugin interface describes

	virtual bool CanPatchExecutable(const std::string &exePath)
	{
		return !m_plugin.CanPatchExecutable || m_plugin.CanPatchExecutable(ansiToUtf8(exePath).c_str());
	}

	// New-style plugins will describe their settings as data instead
	virtual bool Configure(HWND)
	{
		return true;
	}

	virtual void CheckReady(const MPQDRAFTREADINESS2 *lpContext)
	{
		if (m_plugin.CheckReady)
			m_plugin.CheckReady(lpContext);
	}

	virtual DWORD CountModules()
	{
		DWORD nModules = 0;
		return m_plugin.GetModules && m_plugin.GetModules(NULL, 0, &nModules) ? nModules : 0;
	}

	virtual bool GetModules(std::vector<MPQDRAFTPLUGINMODULE> &modules)
	{
		if (!m_plugin.GetModules)
			return true;

		std::vector<MPQDRAFTMODULE2> buffer(MAX_AUXILIARY_MODULES);
		DWORD nModules = 0;
		if (!m_plugin.GetModules(buffer.data(), (DWORD)buffer.size(), &nModules) || nModules > buffer.size())
			return false;

		// ID 0 is the plugin's own file, the highest IDs are for its settings, and a name cut off would name a different file.
		// The patcher and the game need the names in the system code page.
		std::vector<MPQDRAFTPLUGINMODULE> converted;
		for (DWORD i = 0; i < nModules; i++)
		{
			if (buffer[i].dwModuleID == 0 || buffer[i].dwModuleID >= MPQDRAFT_FIRST_RESERVED_MODULE_ID || !memchr(buffer[i].szFileName, '\0', sizeof(buffer[i].szFileName)))
				return false;

			std::string fileName;
			if (!utf8ToAnsi(buffer[i].szFileName, fileName) || fileName.length() >= MPQDRAFT_MAX_PATH)
				return false;

			MPQDRAFTPLUGINMODULE module = {};
			module.dwComponentID = m_dwID;
			module.dwModuleID = buffer[i].dwModuleID;
			module.bExecute = FALSE;
			strcpy(module.szModuleFileName, fileName.c_str());
			converted.push_back(module);
		}

		modules.insert(modules.end(), converted.begin(), converted.end());
		return true;
	}

	virtual std::string GetErrorMessage()
	{
		char szMessage[MESSAGE_BUFFER_SIZE] = "";
		if (!m_plugin.GetErrorMessage || !m_plugin.GetErrorMessage(szMessage, sizeof(szMessage)))
			return std::string();

		szMessage[sizeof(szMessage) - 1] = '\0';
		return szMessage;
	}

	virtual bool Initialize()
	{
		return m_lpServer2 && m_plugin.InitializePlugin(m_lpServer2);
	}

	virtual void OnGameExit()
	{
		if (m_plugin.OnGameExit)
			m_plugin.OnGameExit();
	}

	virtual void OnMPQChange(DWORD dwChange, const MPQDRAFTMPQINFO2 *lpMPQ)
	{
		if (m_plugin.OnMPQChange)
			m_plugin.OnMPQChange(dwChange, lpMPQ);
	}

	virtual bool WantsGameWindow() const
	{
		return m_plugin.OnGameWindow != NULL;
	}

	virtual void OnGameWindow(HWND hWnd)
	{
		if (m_plugin.OnGameWindow)
			m_plugin.OnGameWindow(hWnd);
	}

	virtual bool HasPrepareGame() const
	{
		return m_plugin.PrepareGame != NULL;
	}

	virtual bool PrepareGame(const MPQDRAFTLAUNCH2 *lpLaunch)
	{
		return !m_plugin.PrepareGame || m_plugin.PrepareGame(lpLaunch);
	}

private:
	// A copy, so a plugin can't change its functions after being checked
	const MPQDRAFTPLUGIN2 m_plugin;
	const MPQDRAFTSERVER2 *m_lpServer2;
};

// What new-style plugins are told about MPQDraft
static const DWORD MPQDRAFT_VERSION = VER_MAJOR * 10000 + VER_MINOR * 100 + VER_PATCH;
// The language in them is filled in by SetPluginLanguage, before any plugin gets them.
static MPQDRAFTHOST2 SetupHost = { sizeof(MPQDRAFTHOST2), MPQDRAFT_VERSION, MPQDRAFT_HOST_SETUP, "" };
static MPQDRAFTHOST2 GameHost = { sizeof(MPQDRAFTHOST2), MPQDRAFT_VERSION, MPQDRAFT_HOST_GAME, "" };
// Whether SetPluginLanguage has been called
static bool bLanguageSet = false;

// The host plugins get outside the game in place of SetupHost, if any
static const MPQDRAFTHOST2 *lpSharedSetupHost = NULL;

const MPQDRAFTHOST2 *GetSetupHost()
{
	return lpSharedSetupHost ? lpSharedSetupHost : &SetupHost;
}

void SetSetupHost(const MPQDRAFTHOST2 *lpHost)
{
	lpSharedSetupHost = lpHost;
}

void SharePluginHost(HMODULE hPatcherDLL)
{
	typedef void (WINAPI *SetHostPtr)(const MPQDRAFTHOST2 *);
	SetHostPtr pfnSetHost = hPatcherDLL ? FunctionCast<SetHostPtr>(GetProcAddress(hPatcherDLL, "MPQDraftSetHost")) : NULL;
	if (pfnSetHost)
	{
		if (!bLanguageSet)
			SetPluginLanguage(NULL);
		pfnSetHost(GetSetupHost());
	}
}

bool IsLanguageTag(LPCSTR lpszLanguage)
{
	const size_t nLength = lpszLanguage ? strlen(lpszLanguage) : 0;
	if (nLength == 0 || nLength >= sizeof(SetupHost.szLanguage) || lpszLanguage[0] == '-')
		return false;
	for (size_t i = 0; i < nLength; i++)
	{
		const char c = lpszLanguage[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'))
			return false;
	}
	return true;
}

void GetWindowsLanguage(LPSTR lpszLanguage, DWORD nBufferSize)
{
	char szLanguage[16] = "", szCountry[16] = "";
	const LCID lcid = MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT);
	if (!GetLocaleInfoA(lcid, LOCALE_SISO639LANGNAME, szLanguage, sizeof(szLanguage)) || !IsLanguageTag(szLanguage))
		strcpy(szLanguage, "en");

	if (GetLocaleInfoA(lcid, LOCALE_SISO3166CTRYNAME, szCountry, sizeof(szCountry)) && IsLanguageTag(szCountry))
		snprintf(lpszLanguage, nBufferSize, "%s-%s", szLanguage, szCountry);
	else
		snprintf(lpszLanguage, nBufferSize, "%s", szLanguage);
}


bool SetPluginLanguage(LPCSTR lpszLanguage)
{
	char szLanguage[sizeof(SetupHost.szLanguage)] = "";
	if (lpszLanguage && *lpszLanguage)
	{
		if (!IsLanguageTag(lpszLanguage))
			return false;
		strcpy(szLanguage, lpszLanguage);
	}
	else
		GetWindowsLanguage(szLanguage, sizeof(szLanguage));

	// In place, as plugins keep the host they're given
	strcpy(SetupHost.szLanguage, szLanguage);
	strcpy(GameHost.szLanguage, szLanguage);
	bLanguageSet = true;
	return true;
}

std::string GetPluginLanguage(DWORD dwWhere)
{
	if (!bLanguageSet)
		SetPluginLanguage(NULL);
	// A shared host isn't ours, so it's not relied on to end its text
	const char *lpszLanguage = dwWhere == MPQDRAFT_HOST_GAME ? GameHost.szLanguage : GetSetupHost()->szLanguage;
	return std::string(lpszLanguage, strnlen(lpszLanguage, sizeof(SetupHost.szLanguage)));
}

DWORD GetMPQDraftVersion()
{
	return MPQDRAFT_VERSION;
}

// Checks that a new-style plugin has everything that isn't optional
static bool IsUsablePlugin2(const MPQDRAFTPLUGIN2 *lpPlugin)
{
	return lpPlugin
		&& lpPlugin->cbSize >= MPQDRAFTPLUGIN2_SIZE_V1
		&& lpPlugin->InitializePlugin;
}

// Finds GetMPQDraftPlugin2 under its plain name, or as MinGW or Visual C++ name
// a WINAPI function exported with __declspec(dllexport)
static GetMPQDraftPlugin2Ptr FindGetMPQDraftPlugin2(IN HMODULE hDLLModule)
{
	static const char *const names[] = { "GetMPQDraftPlugin2", "GetMPQDraftPlugin2@8", "_GetMPQDraftPlugin2@8" };
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		FARPROC pfn = GetProcAddress(hDLLModule, names[i]);
		if (pfn)
			return FunctionCast<GetMPQDraftPlugin2Ptr>(pfn);
	}
	return NULL;
}

bool HasNewStyleEntryPoint(IN HMODULE hDLLModule)
{
	return FindGetMPQDraftPlugin2(hDLLModule) != NULL;
}

CPlugin *LoadPlugin(IN HMODULE hDLLModule, IN DWORD dwWhere, IN OPTIONAL IMPQDraftServer *lpServer, IN OPTIONAL const MPQDRAFTSERVER2 *lpServer2)
{
	// New-style plugins come first, as a plugin may export both
	GetMPQDraftPlugin2Ptr pGetMPQDraftPlugin2 = FindGetMPQDraftPlugin2(hDLLModule);
	if (pGetMPQDraftPlugin2)
	{
		const MPQDRAFTPLUGIN2 *lpPlugin = NULL;
		if (!bLanguageSet)
			SetPluginLanguage(NULL);
		const MPQDRAFTHOST2 *lpHost = dwWhere == MPQDRAFT_HOST_GAME ? &GameHost : GetSetupHost();
		if (!pGetMPQDraftPlugin2(lpHost, &lpPlugin) || !IsUsablePlugin2(lpPlugin))
			return NULL;

		// Only what both the plugin and this version of MPQDraft know of is used. Functions
		// added after the plugin was built are left as NULL.
		MPQDRAFTPLUGIN2 plugin;
		memset(&plugin, 0, sizeof(plugin));
		memcpy(&plugin, lpPlugin, lpPlugin->cbSize < sizeof(plugin) ? lpPlugin->cbSize : sizeof(plugin));
		plugin.cbSize = sizeof(plugin);
		return new CNewStylePlugin(plugin, lpServer2);
	}

	GetMPQDraftPluginPtr pGetMPQDraftPlugin = FunctionCast<GetMPQDraftPluginPtr>(GetProcAddress(hDLLModule, "GetMPQDraftPlugin"));
	IMPQDraftPlugin *pPlugin = NULL;
	if (!pGetMPQDraftPlugin || !pGetMPQDraftPlugin(&pPlugin) || !pPlugin)
		return NULL;

	return new COldStylePlugin(pPlugin, dwWhere, lpServer);
}

#endif // _WIN32
