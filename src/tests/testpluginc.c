/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testpluginc.c : A new-style plugin written in C, for the unit tests. It shows
// that MPQDraftPlugin.h works from C, and that a plugin can export
// GetMPQDraftPlugin2 with __declspec(dllexport) alone, without a .def file.
// It's named "C test plugin".

#include <windows.h>
#include <string.h>
#include "core/MPQDraftPlugin.h"

static BOOL WINAPI Identify(LPDWORD lpdwPluginID)
{
	*lpdwPluginID = 0x54455343;  // "TESC"
	return TRUE;
}

static BOOL WINAPI GetPluginName(LPSTR lpszPluginName, DWORD nNameBufferLength)
{
	static const char szName[] = "C test plugin";
	if (nNameBufferLength < sizeof(szName))
		return FALSE;
	memcpy(lpszPluginName, szName, sizeof(szName));
	return TRUE;
}

static BOOL WINAPI InitializePlugin(const MPQDRAFTSERVER2 *lpMPQDraftServer)
{
	(void)lpMPQDraftServer;
	return TRUE;
}

static MPQDRAFTPLUGIN2 Plugin;

__declspec(dllexport) BOOL WINAPI GetMPQDraftPlugin2(const MPQDRAFTHOST2 *lpHost, const MPQDRAFTPLUGIN2 **lppMPQDraftPlugin)
{
	(void)lpHost;
	memset(&Plugin, 0, sizeof(Plugin));
	Plugin.cbSize = sizeof(Plugin);
	Plugin.Identify = Identify;
	Plugin.GetPluginName = GetPluginName;
	Plugin.InitializePlugin = InitializePlugin;
	*lppMPQDraftPlugin = &Plugin;
	return TRUE;
}
