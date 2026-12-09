/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginLoader.h : MPQDraft's own view of a plugin, for both old-style plugins
// (GetMPQDraftPlugin and IMPQDraftPlugin) and new-style ones (GetMPQDraftPlugin2
// and MPQDRAFTPLUGIN2). Used both by MPQDraft itself and by the patcher DLL
// inside the game.
//
// The two styles differ in how they pass text and buffers, so the rest of
// MPQDraft goes through CPlugin, and the conversions and checks are all here.

#ifndef PLUGINLOADER_H
#define PLUGINLOADER_H

#include <string>
#include <vector>
#include "core/MPQDraftPlugin.h"
#include "core/System.h"

class CPlugin
{
public:
	virtual ~CPlugin() {}

	// Whether the plugin exports GetMPQDraftPlugin2
	virtual bool IsNewStyle() const = 0;

	// The plugin's component number, which its modules are given. Old-style
	// plugins choose theirs, read once when the plugin is loaded. New-style
	// plugins are given one by MPQDraft with SetID.
	DWORD GetID() const { return m_dwID; }
	void SetID(DWORD dwID) { m_dwID = dwID; }

	// The plugin's name. Old-style plugins give it when they're loaded, and
	// new-style plugins' comes from their description, set with SetName.
	const std::string &GetName() const { return m_name; }
	void SetName(const std::string &name) { m_name = name; }

	// Whether the plugin can be used with the program. If not, reason gets the
	// errors the plugin reported as it refused, or is left empty if it gave
	// none. See CPlugin's reasons, below.
	virtual bool CanPatchExecutable(const std::string &exePath, std::string &reason) = 0;
	virtual bool Configure(HWND hParentWnd) = 0;
	// Asks the plugin whether it's ready, as MPQDRAFTPLUGIN2::CheckReady.
	// Problems are reported through lpContext.
	virtual void CheckReady(const MPQDRAFTREADINESS2 *lpContext) = 0;

	// How many data files the plugin says it has, not counting itself. Used to
	// check the selection against MPQDraft's limits, so a plugin that says it
	// has too many makes the selection invalid.
	virtual DWORD CountModules() = 0;

	// Gets the plugin's data files, not counting the plugin itself, with their
	// component IDs set. Fails if the plugin gives more than MPQDraft can take,
	// or contradicts itself. If the plugin's own GetModules failed, reason gets
	// the errors it reported, as for CanPatchExecutable. If MPQDraft refused
	// what the plugin gave, it's left empty.
	//
	// The reasons are the errors a new-style plugin reports with
	// MPQDRAFTCALL2::Report in a call that fails, one to a line, each cut at a
	// whole letter if it's too long. They're meant to be UTF-8, which the caller
	// checks. Old-style plugins never give one.
	virtual bool GetModules(std::vector<MPQDRAFTPLUGINMODULE> &modules, std::string &reason) = 0;

	// Only in the game
	virtual bool Initialize() = 0;

	// Tells the plugin that the game is exiting. Only new-style plugins are
	// told, as old-style plugins never get TerminatePlugin.
	virtual void OnGameExit() = 0;

	// Tells the plugin that an MPQ opened or closed in the game. Only new-style
	// plugins are told.
	virtual void OnMPQChange(DWORD dwChange, const MPQDRAFTMPQINFO2 *lpMPQ) = 0;

	// Whether the plugin asks to be told of the game's first window, which
	// only new-style plugins can. MPQDraft only watches for it if one does.
	virtual bool WantsGameWindow() const = 0;

	// Tells the plugin that the game's first window is shown
	virtual void OnGameWindow(HWND hWnd) = 0;

	// Whether the plugin has something to do before the game is started,
	// which only new-style plugins can
	virtual bool HasPrepareGame() const = 0;

	// Has the plugin prepare for the game that's about to be started, in the
	// program that starts it. False if the plugin stops the game from
	// starting. True if the plugin has no such step.
	virtual bool PrepareGame(const MPQDRAFTLAUNCH2 *lpLaunch) = 0;

protected:
	CPlugin() : m_dwID(0) {}

	DWORD m_dwID;
	std::string m_name;
};

// The longest message a plugin may report, in bytes
static const size_t MAX_PLUGIN_MESSAGE = 4096;

// A message a plugin reported, cut off at nMaxBytes if it's longer, before a
// letter that doesn't fit rather than in the middle of it
std::string CutPluginMessage(LPCSTR lpszMessage, size_t nMaxBytes = MAX_PLUGIN_MESSAGE);

// MPQDraft's version, as new-style plugins are told it, as YYYYMMDD
DWORD GetMPQDraftVersion();

/*
	The hosts new-style plugins are given, and the language in them, belong to
	the process: a plugin keeps the host it's given for as long as it's loaded,
	and reads the language from it whenever it shows a message, so there is one
	of each, and changing the language changes it in place. The patcher DLL has
	its own, as a module of its own, which it sets from the patch request, or
	points at the program's with SetSetupHost. Tests that change the language
	put it back with SetPluginLanguage("").
*/

// Whether text is a language tag new-style plugins can be told: 1 to 15
// English letters, digits and '-', not starting with '-'
bool IsLanguageTag(LPCSTR lpszLanguage);

// Sets the language new-style plugins are told, in MPQDRAFTHOST2::szLanguage,
// including those already loaded. NULL or an empty string sets the Windows
// display language, which plugins are told until this is called. Returns
// false, changing nothing, if it isn't a language tag.
bool SetPluginLanguage(LPCSTR lpszLanguage);

// The language last given to SetPluginLanguage, as given, or an empty string
// if it was none, for the Windows display language. Whoever starts the game
// gives the same in the patch request, for the plugins in the game.
std::string GetChosenPluginLanguage();

// The language new-style plugins are told, as a language tag, outside the game
// with MPQDRAFT_HOST_SETUP, or in it with MPQDRAFT_HOST_GAME. Plugins'
// descriptions are shown in it too.
std::string GetPluginLanguage(DWORD dwWhere);

// The host new-style plugins get outside the game, with MPQDRAFT_HOST_SETUP.
// A program that has plugins loaded gives it to the patcher DLL in the patch
// request, so those that prepare the game get the host they have already.
const MPQDRAFTHOST2 *GetSetupHost();

// Has LoadPlugin give new-style plugins this host outside the game, in place
// of its own, until it's called again. NULL goes back to its own. Used by the
// patcher DLL, which has its own copy of this code, to give plugins the host
// they already got from the program that loaded the DLL.
void SetSetupHost(IN OPTIONAL const MPQDRAFTHOST2 *lpHost);

/*
	LoadPlugin
	Gets the plugin in an already loaded DLL. Prefers GetMPQDraftPlugin2 when a
	plugin exports both.

	Returns the plugin, to be freed with delete, or NULL if the DLL isn't a
	usable plugin. Deleting it doesn't unload the DLL.

	Parameters:
		hDLLModule [in] - The plugin's DLL
		dwWhere [in] - MPQDRAFT_HOST_SETUP or MPQDRAFT_HOST_GAME, which
		new-style plugins are told
		lpServer [in, optional] - What old-style plugins get in
		InitializePlugin. Only needed inside the game.
		lpServer2 [in, optional] - What new-style plugins get in
		InitializePlugin. Only needed inside the game.
*/
CPlugin *LoadPlugin(IN LibraryHandle hDLLModule, IN DWORD dwWhere, IN OPTIONAL IMPQDraftServer *lpServer, IN OPTIONAL const MPQDRAFTSERVER2 *lpServer2);

// Whether LoadPlugin would load the DLL as a new-style plugin, by calling its GetMPQDraftPlugin2. Runs nothing in the plugin.
bool HasNewStyleEntryPoint(IN LibraryHandle hDLLModule);

#endif // PLUGINLOADER_H
