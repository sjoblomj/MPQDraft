/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testpluginboth.cpp : A plugin in C++ with both interfaces, for the unit
// tests, exported as the plugin SDK's guide says: GetMPQDraftPlugin2 by its
// declaration, and GetMPQDraftPlugin by testpluginboth.def. Neither definition
// says extern "C", as plugins written before the header did don't. Its
// description is testpluginboth.ini.

#include <windows.h>
#include <string.h>
#include "core/MPQDraftPlugin.h"

class CBothPlugin : public IMPQDraftPlugin
{
public:
	BOOL WINAPI Identify(LPDWORD lpdwPluginID) override { *lpdwPluginID = 0x48544F42; return TRUE; }
	BOOL WINAPI GetPluginName(LPSTR lpszPluginName, DWORD nNameBufferLength) override
	{
		if (nNameBufferLength < sizeof("Both test plugin"))
			return FALSE;
		strcpy(lpszPluginName, "Both test plugin");
		return TRUE;
	}
	BOOL WINAPI CanPatchExecutable(LPCSTR) override { return TRUE; }
	BOOL WINAPI Configure(HWND) override { return TRUE; }
	BOOL WINAPI ReadyForPatch() override { return TRUE; }
	BOOL WINAPI GetModules(MPQDRAFTPLUGINMODULE *, LPDWORD lpnNumModules) override { *lpnNumModules = 0; return TRUE; }
	BOOL WINAPI InitializePlugin(IMPQDraftServer *) override { return TRUE; }
	BOOL WINAPI TerminatePlugin() override { return TRUE; }
};

static CBothPlugin g_plugin;

BOOL WINAPI GetMPQDraftPlugin(IMPQDraftPlugin **lppMPQDraftPlugin)
{
	*lppMPQDraftPlugin = &g_plugin;
	return TRUE;
}

static BOOL WINAPI InitializePlugin2(const MPQDRAFTSERVER2 *)
{
	return TRUE;
}

static MPQDRAFTPLUGIN2 g_plugin2;

BOOL WINAPI GetMPQDraftPlugin2(const MPQDRAFTHOST2 *, const MPQDRAFTPLUGIN2 **lppMPQDraftPlugin)
{
	memset(&g_plugin2, 0, sizeof(g_plugin2));
	g_plugin2.cbSize = sizeof(g_plugin2);
	g_plugin2.InitializePlugin = InitializePlugin2;
	*lppMPQDraftPlugin = &g_plugin2;
	return TRUE;
}
