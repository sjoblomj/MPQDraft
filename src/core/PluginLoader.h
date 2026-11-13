/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginLoader.h : Gets a plugin's interface from its DLL, for both old-style
// plugins (GetMPQDraftPlugin) and new-style ones (GetMPQDraftPlugin2). Used both
// by MPQDraft itself and by the patcher DLL inside the game.
//
// New-style plugins are wrapped in an adapter that looks like an old-style
// IMPQDraftPlugin, so the rest of MPQDraft only has to deal with one kind.

#ifndef PLUGINLOADER_H
#define PLUGINLOADER_H

#ifdef _WIN32

#include <windows.h>
#include "MPQDraftPlugin.h"

struct LOADEDPLUGININTERFACE
{
	// The plugin's interface, or an adapter for a new-style plugin
	IMPQDraftPlugin *pPlugin;
	// Whether it's a new-style plugin, and pPlugin an adapter
	BOOL bNewStyle;
};

/*
	LoadPluginInterface
	Gets the interface of the plugin in an already loaded DLL. Prefers
	GetMPQDraftPlugin2 when a plugin exports both.

	Returns TRUE on success, and FALSE if the DLL isn't a usable plugin.

	Parameters:
		hDLLModule [in] - The plugin's DLL
		lpServer [in, optional] - What new-style plugins get in
		InitializePlugin. Only needed inside the game.
		lpLoaded [out] - Receives the interface. Free it with
		FreePluginInterface.
*/
BOOL LoadPluginInterface(IN HMODULE hDLLModule, IN OPTIONAL const MPQDRAFTSERVER2 *lpServer, OUT LOADEDPLUGININTERFACE *lpLoaded);

// Frees what LoadPluginInterface made. Doesn't unload the DLL.
void FreePluginInterface(IN LOADEDPLUGININTERFACE *lpLoaded);

#endif // _WIN32

#endif // PLUGINLOADER_H
