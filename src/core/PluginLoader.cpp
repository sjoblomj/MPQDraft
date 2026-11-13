/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#ifdef _WIN32

#include "PluginLoader.h"
#include "PatcherApi.h"
#include <string.h>

typedef BOOL (WINAPI *GetMPQDraftPlugin2Ptr)(OUT const MPQDRAFTPLUGIN2 **lppMPQDraftPlugin);

// Makes a new-style plugin look like an old-style one. Functions the plugin
// left out behave as the plugin interface describes.
class CPlugin2Adapter : public IMPQDraftPlugin
{
public:
	CPlugin2Adapter(const MPQDRAFTPLUGIN2 &plugin, const MPQDRAFTSERVER2 *lpServer)
		: m_plugin(plugin), m_lpServer(lpServer)
	{
	}

	virtual BOOL WINAPI Identify(LPDWORD lpdwPluginID)
	{
		return m_plugin.Identify(lpdwPluginID);
	}

	virtual BOOL WINAPI GetPluginName(LPSTR lpszPluginName, DWORD nNameBufferLength)
	{
		return m_plugin.GetPluginName(lpszPluginName, nNameBufferLength);
	}

	virtual BOOL WINAPI CanPatchExecutable(LPCSTR lpszEXEFileName)
	{
		return m_plugin.CanPatchExecutable ? m_plugin.CanPatchExecutable(lpszEXEFileName) : TRUE;
	}

	// New-style plugins will describe their settings as data instead
	virtual BOOL WINAPI Configure(HWND)
	{
		return TRUE;
	}

	virtual BOOL WINAPI ReadyForPatch()
	{
		return m_plugin.ReadyForPatch ? m_plugin.ReadyForPatch() : TRUE;
	}

	virtual BOOL WINAPI GetModules(MPQDRAFTPLUGINMODULE *lpPluginModules, LPDWORD lpnNumModules)
	{
		if (m_plugin.GetModules)
			return m_plugin.GetModules(lpPluginModules, lpnNumModules);

		*lpnNumModules = 0;
		return TRUE;
	}

	// New-style plugins get the server given to LoadPluginInterface instead
	virtual BOOL WINAPI InitializePlugin(IMPQDraftServer *)
	{
		return m_lpServer ? m_plugin.InitializePlugin(m_lpServer) : FALSE;
	}

	virtual BOOL WINAPI TerminatePlugin()
	{
		return m_plugin.TerminatePlugin ? m_plugin.TerminatePlugin() : TRUE;
	}

private:
	// A copy, so a plugin can't change its functions after being checked
	const MPQDRAFTPLUGIN2 m_plugin;
	const MPQDRAFTSERVER2 *m_lpServer;
};

// Checks that a new-style plugin has everything that isn't optional
static BOOL IsUsablePlugin2(const MPQDRAFTPLUGIN2 *lpPlugin)
{
	return lpPlugin
		&& lpPlugin->cbSize >= sizeof(MPQDRAFTPLUGIN2)
		&& lpPlugin->Identify
		&& lpPlugin->GetPluginName
		&& lpPlugin->InitializePlugin;
}

BOOL LoadPluginInterface(IN HMODULE hDLLModule, IN OPTIONAL const MPQDRAFTSERVER2 *lpServer, OUT LOADEDPLUGININTERFACE *lpLoaded)
{
	lpLoaded->pPlugin = NULL;
	lpLoaded->bNewStyle = FALSE;

	// New-style plugins come first, as a plugin may export both
	GetMPQDraftPlugin2Ptr pGetMPQDraftPlugin2 = (GetMPQDraftPlugin2Ptr)GetProcAddress(hDLLModule, "GetMPQDraftPlugin2");
	if (pGetMPQDraftPlugin2)
	{
		const MPQDRAFTPLUGIN2 *lpPlugin = NULL;
		if (!pGetMPQDraftPlugin2(&lpPlugin) || !IsUsablePlugin2(lpPlugin))
			return FALSE;

		// Only the part of the structure this version of MPQDraft knows of is used
		MPQDRAFTPLUGIN2 plugin;
		memcpy(&plugin, lpPlugin, sizeof(plugin));
		plugin.cbSize = sizeof(plugin);

		lpLoaded->pPlugin = new CPlugin2Adapter(plugin, lpServer);
		lpLoaded->bNewStyle = TRUE;
		return TRUE;
	}

	GetMPQDraftPluginPtr pGetMPQDraftPlugin = (GetMPQDraftPluginPtr)GetProcAddress(hDLLModule, "GetMPQDraftPlugin");
	if (!pGetMPQDraftPlugin || !pGetMPQDraftPlugin(&lpLoaded->pPlugin) || !lpLoaded->pPlugin)
	{
		lpLoaded->pPlugin = NULL;
		return FALSE;
	}

	return TRUE;
}

void FreePluginInterface(IN LOADEDPLUGININTERFACE *lpLoaded)
{
	if (lpLoaded->bNewStyle)
		delete static_cast<CPlugin2Adapter *>(lpLoaded->pPlugin);

	lpLoaded->pPlugin = NULL;
	lpLoaded->bNewStyle = FALSE;
}

#endif // _WIN32
