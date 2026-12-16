/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// How MPQDraft works. Storm keeps a list of all open MPQs, sorted by the priority given to SFileOpenArchive, and searches it in order when a file is opened with NULL for the archive. So the patch MPQs only have to be opened with a higher priority than the game's, and Storm does the rest.
//
// What's left for us:
// - Some functions take an archive, and don't search the list. With the Extended Redirect option, they're hooked and made to.
// - The processes the game starts, and the DLLs it loads, have to be patched as well.
// - The patch MPQs are opened as the process starts, before any of the game's code runs, or once the game loads Storm (see LocateLateStorm), and closed and opened again with the game's own (see PatchOpenArchive).
// - Plugins are loaded, and given what they need.

#include <windows.h>
#include "common/QHookAPI.h"
#include "core/PatcherApi.h"
#include "dll/Patcher.h"

extern "C" BOOL WINAPI MPQDraftInitialize(IN MPQDRAFTPATCHERDATA *pData, IN DWORD nDataSize);
  BOOL LoadContext();
  BOOL IsPatchTarget();
  BOOL PatchFunctions();
  BOOL LocateStorm();
  BOOL GetFunctionPointers();
  BOOL PatchModuleFunctions(HMODULE hModule);
  BOOL LoadPatchMPQs();
  void ShowPatchMPQError();
  BOOL LoadPlugins(OUT BOOL *lpbStoppedByPlugin);

  BOOL MPQDraftTerminate();
  BOOL UnloadPatchMPQs();

void MPQDraftAbort();

// What old-style plugins get, to ask for their modules. See IMPQDraftServer.
class CPluginServer : public IMPQDraftServer
{
private:
	BOOL m_bReady;

	DWORD m_nModules;
	MPQDRAFTPLUGINMODULE *m_pModules;

public:
	CPluginServer();

	BOOL SetModules(IN MPQDRAFTPLUGINMODULE *pModules, IN DWORD nModules);

	virtual BOOL WINAPI GetPluginModule(IN DWORD dwPluginID, IN DWORD dwModuleID, OUT LPSTR lpszFileName);
};
