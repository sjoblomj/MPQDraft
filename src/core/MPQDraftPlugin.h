/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

/*
	MPQDraftPlugin.h
	The central hive of the MPQDraft plugin system.

	In addition to the standard MPQ "adding" functionality of MPQDraft,
	MPQDraft also supports a powerful plugin system to acommodate addition
	methods of patching. These plugins are specially constructed DLLs which
	1) Export the GetMPQDraftPlugin function, and 2) Impliment the
	IMPQDraftPlugin interface. New plugins can instead export
	GetMPQDraftPlugin2 and fill in an MPQDRAFTPLUGIN2 structure; see
	NEW-STYLE PLUGINS at the end of this file. Up to 32 plugins may be
	loaded in one patching session, with up to 64 MPQs. Before 2026, it was
	8 of each.

	- PLUGIN MODULES -
	MPQDraft supports the creation of completely self-contained SEMPQs. But,
	this ability creates a palette of problems all its own. All of a plugin's
	data files have to be packed into the SEMPQ. This means that a special
	mechanism is needed, to marshall the data files from the plugin to the
	SEMPQ, and back to the plugin; this is the plugin module system. Each data
	file of the plugin is referred to as a "module", and identified by
	a pair of DWORDs: a plugin ID, and a module ID. The plugin ID is the
	globally unique ID of the plugin; the module ID is the plugin-specific ID
	of the module.

	The plugin's own DLL is always module 0, and is the only module that's
	run. The plugin lists its other files with IMPQDraftPlugin::GetModules
	on the setup side, and finds them in the game with
	IMPQDraftServer::GetPluginModule:
	- When the game is patched from MPQDraft, the modules stay where they
	are, and GetPluginModule gives the paths the plugin listed.
	- When a SEMPQ is made, each module is packed into it. When the SEMPQ is
	run, it unpacks each plugin's modules into a temporary folder of the
	plugin's own, under their own file names, so a DLL the plugin needs can
	be found beside it. GetPluginModule then gives that path. The folder is
	deleted once the game has ended. Before 2026, the files were unpacked
	as Embedded*.tmp, without their names.
	A plugin can't rely on its modules being where they were on the setup
	side, and should always ask GetPluginModule for them in the game. All
	plugins together may have up to 256 modules besides their DLLs, and
	besides the ones MPQDraft makes for their settings.

	- SETUP SIDE -
	There are two halves to each plugin: a setup side and a patching side. The
	setup side is when the plugin gets loaded in MPQDraft, and displayed in
	the plugin list, in either the patching wizard or SEMPQ wizard, or used
	from MPQDraft's command line. An old-style plugin is loaded when it's
	added, or when the plugin page of a wizard first opens, for each plugin
	added earlier, as it has to be run to learn its name. It stays loaded
	until the wizard is closed, or, if a patch is performed, until the game
	has ended. This allows plugins to get the opportunity to delete any
	temporary files that were created for the patch.

	Order and timing of calls to setup-side plugin functions:

	When the plugin is loaded:
	1. The plugin gets loaded with LoadLibraryEx and
	LOAD_WITH_ALTERED_SEARCH_PATH, so the DLLs it imports are looked for in
	its own folder first.
	2. The plugin's GetMPQDraftPlugin function gets called to obtain the
	plugin's IMPQDraftPlugin interface.
	3. IMPQDraftPlugin::Identify gets called.
	4. IMPQDraftPlugin::GetPluginName gets called.
	If MPQDraft crashes while a plugin is loaded, it remembers the plugin,
	and lists it as having crashed, without loading it, until it's added
	again.

	When the patch wizard's plugin page is shown, or its game changes:
	- IMPQDraftPlugin::CanPatchExecutable gets called for the currently
	selected executable. A plugin that can't patch it is shown greyed out,
	and can't be ticked. The SEMPQ wizard doesn't ask, as the player may
	have another version of the game. The command line asks, and refuses a
	plugin that can't patch the program. MPQDraft's first wizards hid such
	plugins instead, and its Qt wizards didn't ask until 2026.

	If the "Configure" button is clicked while a plugin is selected:
	- IMPQDraftPlugin::Configure is called, with the HWND to the wizard in
	use. This allows the plugin to create a modal dialog with various plugin
	settings. The command line never calls it.

	When "Launch" or "Create SEMPQ" is pressed, or the command line patches
	or makes a SEMPQ, for each ticked plugin:
	1. IMPQDraftPlugin::ReadyForPatch is called to discern whether the plugin
	is properly configured, and ready to perform the patch. If it isn't,
	MPQDraft says so, and suggests configuring it, and nothing is started.
	2. IMPQDraftPlugin::GetModules is called to obtain the number of plugin
	modules the plugin will require.
	3. IMPQDraftPlugin::GetModules is called again to get the plugin's
	modules. If either call fails, MPQDraft says so, and stops.

	Either after the patch is completed or the wizard is cancelled:
	- FreeLibrary is called to unload the plugin. The plugin is responsible
	for cleaning up any data files it created temporarily.

	NOTE: Old-style plugins are not loaded on the setup side when a SEMPQ is
	run, only in the game. New-style plugins are; see
	MPQDRAFTPLUGIN2::PrepareGame.

	- PATCHING SIDE -
	The patching side is when a plugin gets loaded by the MPQDraft patching
	kernel. The plugin will be loaded inside the patchee (the process being
	patched) BEFORE any patchee code gets executed, but after any DLLs the
	patchee uses are loaded and initialized (DllMain is called). This means
	that plugins will be able to modify initialized data in the patchee, but
	not uninitialized data. If the latter is necessary, a thread can be
	spawned by the plugin to wait until the data has been initialized.
	New-style plugins can instead be told when the game's first window is
	shown; see MPQDRAFTPLUGIN2::OnGameWindow.

	Order and timing of calls to patching-side plugin functions:

	After MPQDraft performs its own initializations, and opens the patch
	MPQs, it will load each selected plugin. The game hasn't opened any MPQs
	of its own yet, so through Storm a plugin finds only what's in the patch
	MPQs:
	1. LoadLibrary gets called to load the plugin inside the patch target.
	2. GetMPQDraftPlugin gets called to obtain an IMPQDraftPlugin interface.
	3. IMPQDraftPlugin::InitializePlugin gets called with a pointer to the
	MPQDraft server interface, to allow the plugin to locate its data files.

	MPQDraft never calls IMPQDraftPlugin::TerminatePlugin, and the plugin
	DLL itself is never unloaded. Unloading plugins turned out to be unsafe:
	the game can still call functions a plugin has hooked, from any thread,
	right up until the process ends. An old-style plugin that needs to clean
	up must do so itself, when it gets DLL_PROCESS_DETACH. It must beware of
	calls to the functions it has hooked even after that. New-style plugins
	can instead be told when the game exits; see MPQDRAFTPLUGIN2::OnGameExit.
*/

#ifndef QDPLUGIN_H
#define QDPLUGIN_H

#include <stddef.h>	// For offsetof

#ifdef _WIN32
#include <windows.h>
#else
// Stub types for non-Windows builds, the same size as Windows' own
#include <stdint.h>
typedef void* HWND;
typedef void* HANDLE;
typedef void* HMODULE;
typedef int32_t BOOL;
typedef uint32_t DWORD;
typedef char* LPSTR;
typedef const char* LPCSTR;
typedef intptr_t (*FARPROC)(void);
typedef DWORD* LPDWORD;
typedef void* LPVOID;
#define TRUE 1
#define FALSE 0
#define WINAPI
#define IN
#define OUT
#define OPTIONAL
#endif

// Checks a condition when compiling, in C and C++ alike. This header needs C99
// or later, for its // comments, or C++ of any version.
#define MPQDRAFT_CHECK(name, condition) typedef char name[(condition) ? 1 : -1]

MPQDRAFT_CHECK(MPQDraftCheckDWORD, sizeof(DWORD) == 4);
MPQDRAFT_CHECK(MPQDraftCheckBOOL, sizeof(BOOL) == 4);

#ifdef __cplusplus
#define MPQDRAFT_EXTERN_C extern "C"
#else
#define MPQDRAFT_EXTERN_C
#endif

// The structures, so C can name them without "struct"
typedef struct MPQDRAFTPLUGINMODULE MPQDRAFTPLUGINMODULE;
typedef struct MPQDRAFTHOST2 MPQDRAFTHOST2;
typedef struct MPQDRAFTMODULE2 MPQDRAFTMODULE2;
typedef struct MPQDRAFTSERVER2 MPQDRAFTSERVER2;
typedef struct MPQDRAFTPLUGIN2 MPQDRAFTPLUGIN2;
typedef struct MPQDRAFTPLUGININFO2 MPQDRAFTPLUGININFO2;
typedef struct MPQDRAFTREADINESS2 MPQDRAFTREADINESS2;
typedef struct MPQDRAFTSETTING2 MPQDRAFTSETTING2;
typedef struct MPQDRAFTMPQINFO2 MPQDRAFTMPQINFO2;
typedef struct MPQDRAFTLAUNCH2 MPQDRAFTLAUNCH2;
typedef struct MPQDRAFTCALL2 MPQDRAFTCALL2;

// The maximum length of a plugin module's filename. INCLUDES final NULL.
#define MPQDRAFT_MAX_PATH 264

// The maximum length of a plugin's name. INCLUDES final NULL.
#define MPQDRAFT_MAX_PLUGIN_NAME 64

// The maximum length of a file name in UTF-8, as new-style plugins use. INCLUDES
// final NULL. The file name must also fit in MPQDRAFT_MAX_PATH once converted
// to the system code page.
#define MPQDRAFT_MAX_PATH_UTF8 1024

/*
	MPQDRAFTPLUGINMODULE

	Structure used by IMPQDraftPlugin::GetModules to notify MPQDraft of any
	files (called plugin modules) that are to be loaded. Read description of
	that function for more information.
*/
#ifdef _WIN32
#include <pshpack1.h>
#endif

#pragma pack(push, 1)
struct MPQDRAFTPLUGINMODULE
{
	/* dwComponentID: The ID of the plugin. Should be the same value as is
	returned by IMPQDraftPlugin::Identify. Must be globally unique. */
	DWORD dwComponentID;
	/* dwModuleID: The unique ID of the plugin module. This will be used
	instead of the actual filename for identifying plugin modules. Must not
	be 0, which is the plugin's own file. MPQDraft refuses a plugin whose
	modules have 0 or share an ID, unless they're the same file. */
	DWORD dwModuleID;
	// bExecute: Used internally by MPQDraft. Must be set to FALSE.
	BOOL bExecute;
	// szModuleFileName: The absolute path of the plugin module file.
	char szModuleFileName[MPQDRAFT_MAX_PATH];
};
#pragma pack(pop)

#ifdef _WIN32
#include <poppack.h>
#endif

MPQDRAFT_CHECK(MPQDraftCheckPluginModule, sizeof(MPQDRAFTPLUGINMODULE) == 276);

// Old-style plugins are C++ classes, so the old interface is only there in C++.
// C programs can only use the new-style interface, MPQDRAFTPLUGIN2.
#ifdef __cplusplus

/*
	IMPQDraftServer

	Serves as a portal back to MPQDraft, allowing the plugin to
	not only be executed by MPQDraft, but also it communicate with MPQDraft.
	A plugin will be given an IMPQDraftServer pointer when MPQDraft calls
	IMPQDraftPlugin::InitializePlugin.
*/ 
struct IMPQDraftServer
{
	/*
		IMPQDraftServer::GetPluginModule

		Allows a plugin to locate its modules when it is loaded in patch-side.

		Return TRUE on success, and FALSE on failure.

		Parameters:
			dwPluginID [in] - The ID of the plugin who is attempting to locate
			its modules.
			dwModuleID [in] - The ID of the module to be located.
			lpszFileName [out] - Pointer to a buffer where MPQDraft will copy
			the file name of the module to. This buffer should be 
			MPQDRAFT_MAX_PATH characters long.

		Behavior:
			- If lpszFileName is NULL, GetPluginModules will fail.

			- If the buffer pointer to by lpszFileName is shorter than the
			length of the module's filename (which will never be more than
			MPQDRAFT_MAX_PATH), a crash will result.
			- If no module identified by dwPluginID and dwModuleID can be
			found, GetPluginModule will fail.
			- No two modules have identical dwPluginID and dwModuleID, as
			MPQDraft refuses them when the plugin gives them. Before 2026,
			it would arbitrarily choose one to return.

			- If the desired module exists, GetPluginModule will copy the
			filename of the module to lpszFileName.
	*/
	virtual BOOL WINAPI GetPluginModule(DWORD dwPluginID, DWORD dwModuleID, LPSTR lpszFileName) = 0;
};

/*
	IMPQDraftPlugin

	The primary gateway between the MPQDraft patching kernel and the plugin.
	This interface must be fully implimented by every old-style MPQDraft
	plugin. New-style plugins use MPQDRAFTPLUGIN2 instead. MPQDraft will
	obtain this interface when it calls GetMPQDraftPlugin. It will then
	store the interface in its plugin database, and use it in all subsequent
	calls to the plugin.

	NOTE: The specifications for this interface are based on the recommended
	responses. In some places it may be legal to slightly depart from the
	recommended specs (i.e. functions may fail instead of asserting).
*/
struct IMPQDraftPlugin
{
	/*
		IMPQDraftPlugin::Identify

		Identifies the plugin to MPQDraft with a globally unique ID code.

		Returns TRUE on success, and FALSE on failure (which should never
		happen).

		Parameters:
			lpdwPluginID [out] - A pointer to a DWORD that will receive the
			plugin's ID. MPQDraft will supply this DWORD.

		Behavior:
			- If lpdwPluginID is NULL, Identify will assert.

			- On success, Identify will copy its ID to lpdwPluginID.
	*/
	virtual BOOL WINAPI Identify(LPDWORD lpdwPluginID) = 0;

	/*
		GetPluginName

		Retrieves the name of the plugin which will be displayed in the
		plugin list in either of the MPQDraft wizards. This name should also
		include the version of the plugin, i.e. "StarGraft v1.08 QD".

		Returns TRUE on success, and FALSE on failure.

		Parameters:
			lpszPluginName [out] - A pointer to a buffer which will receive
			the name of the plugin. This buffer will by provided by MPQDraft,
			and is 256 chars long. Before 2026, it was usually
			MPQDRAFT_MAX_PLUGIN_NAME chars long, so a name that should also
			work with older versions should fit in that. A name that doesn't
			end within the buffer is cut off.
			nNameBufferLength [in] - The length of the buffer pointed to by
			lpszPluginName, including space for the final NULL.

		Behavior:
			- If lpszPluginName is null, GetPluginName will assert.
			
			- If nNameBufferLength is shorter than the name of the plugin,
			GetPluginName will fail.

			- On success, GetPluginName will copy the plugin name to the
			buffer pointed to by lpszPluginName.
	*/
	virtual BOOL WINAPI GetPluginName(LPSTR lpszPluginName, DWORD nNameBufferLength) = 0;
	/*
		IMPQDraftPlugin::CanPatchExecutable

		Called by MPQDraft in the plugins page of the patch wizard (but not on
		the SEMPQ wizard), and by the command line when it patches. Its return
		value determines whether or not the plugin can be ticked in the list
		of available plugins, as MPQDraft greys out plugins which aren't
		compatible with the currently selected patch target. See SETUP SIDE
		above.

		Returns TRUE if the plugin can patch the selected executable, and
		FALSE if it cannot.

		Parameters:
			lpszEXEFileName [in] - The absolute path of the currently selected
			executable.

		Behavior:
			- If lpszEXEFileName is NULL, CanPatchExecutable will assert.

			- If an error occurs (i.e. the executable cannot be opened or read
			from, CanPatchExecutable will fail.
	*/
	virtual BOOL WINAPI CanPatchExecutable(LPCSTR lpszEXEFileName) = 0;
	/*
		IMPQDraftPlugin::Configure

		Called by MPQDraft from the plugin page in either of the wizards.
		Configure should present the user with settings which can be
		adjusted to change the way the plugin will function (i.e. selecting
		the PAT to use in StarGraft). If necessary, the plugin can create a
		settings dialog. It is recommended that the plugin stores the settings
		from the last time it was configured in the registry, but this is not
		mandatory. Some plugins may even not require any configuration at all,
		in which case this function would be a simple "return TRUE".

		Returns TRUE on success and FALSE on failure.

		Parameters:
			hParentWnd [in] - A handle to the wizard from which Configure was
			called. This handle is to be used exclusively to pass to
			DialogBox, to create a modal dialog. It is NOT to be used to
			attempt to modify the wizard. Such an attempt will probably crash.

		Behavior:
			- If hParentWnd is NULL, Configure will assert.

			- If an error occurs while configuring the plugin, Configure will
			fail.

			- If the configuration completed sucessfully (even if the user
			pressed the "Cancel" button on a dialog), Configure will succeed.
	*/
	virtual BOOL WINAPI Configure(HWND hParentWnd) = 0;

	/*
		IMPQDraftPlugin::ReadyForPatch

		Called by MPQDraft right before a patch, or before a SEMPQ is made,
		to determine whether all plugins are properly configured, and ready
		to patch.

		Returns TRUE if the plugin is configured properly, FALSE if it isn't.
		MPQDraft then tells the user the plugin isn't set up, and suggests
		configuring it. The plugin can't give a reason of its own.
	*/
	virtual BOOL WINAPI ReadyForPatch() = 0;

	/*
		IMPQDraftPlugin::GetModules

		Called twice by MPQDraft right before it is about to perform a patch.
		The first time, MPQDraft collects the number of modules from all
		plugins, so that it can allocate the proper amount of memory to hold
		the list of modules. The second it will be to actually retrieve the
		list of modules. These modules will be packed into an SEMPQ. Or, if
		if a straight patch is being performed, MPQDraft will just pass on the
		module list to the patching kernel.

		Returns TRUE on success, and FALSE on failure.

		Parameters:
			lpPluginModules [out] - A pointer to the memory MPQDraft has
			allocated to hold the list of modules. The plugin must  list each
			module it will require in the patching process. When MPQDraft
			first calls GetModules, lpPluginModules will be NULL.
			lpnNumModules [out] - A pointer to the number of plugin modules
			the plugin will need. All plugins together may have up to 256.
			Before 2026, it was 32. On the second call, it holds the number
			the first call gave. A plugin that gives more modules the second
			time than the first is refused.

		Behavior:
			- If lpnNumModules is NULL, GetModules will assert.

			- If an error occurs, and GetModules is unable to supply the
			required information, GetModules will fail. In this case, MPQDraft
			will abort the patch.

			- If lpPluginModules is non-NULL, GetModules will copy the
			list of modules to lpPluginModules, and give the number of modules
			in lpnNumModules.
			- If lpPluginModules is NULL, GetModules will give the exact
			number of modules it will require in lpnNumModules, and succeed.
	*/
	virtual BOOL WINAPI GetModules(MPQDRAFTPLUGINMODULE *lpPluginModules, LPDWORD lpnNumModules) = 0;

	/*
		IMPQDraftPlugin::InitializePlugin

		Called by MPQDraft from inside the patch target, to allow the plugin
		to perform its patch. It's the only call an old-style plugin gets in
		the game.

		A return value of TRUE indicates that MPQDraft should continue with
		the patch. FALSE indicates that MPQDraft should abort the patch. The
		plugin should report any errors BEFORE it returns FALSE. MPQDraft
		ends the game, and once it has ended, only says the plugin couldn't
		be started, without the reason.

		Parameters:
			lpMPQDraftServer [in] - A pointer to an IMPQDraftServer interface,
			provided by MPQDraft. This interface can be used to locate the
			plugin's modules. This pointer should be saved in case it is
			needed in future use.

		Behavior:
			- If lpMPQDraftServer is NULL, InitializePlugin will assert.

			- If the plugin was unable to perform the patch, and the the patch
			target should be terminated, InitializePlugin will display an
			error message box and return FALSE. MPQDraft will abort the patch.
			- If the plugin was unable to perform the patch, and MPQDraft
			should ignore the error and continue, InitializePlugin will
			return TRUE. MPQDraft will continue the patch.

			- If the patch was performed successfully, InitializePlugin will
			return TRUE.
	*/
	virtual BOOL WINAPI InitializePlugin(IMPQDraftServer *lpMPQDraftServer) = 0;

	/*
		IMPQDraftPlugin::TerminatePlugin

		NOTE: MPQDraft never calls this. See PATCHING SIDE above. The
		description below is the original intent, kept for reference.

		Called by MPQDraft inside the patch target during the shutdown
		process, to allow the plugin to unload any patches it made.

		Returns TRUE on success, and FALSE on failure.

		Behavior:
			- If InitializePlugin was not called previously, TerminatePlugin
			asserts.

			- If the patches performed in InitializePlugin were not
			successfully removed, TerminatePlugin fails.
			- If the patches performed in InitializePlugin were successfully
			removed, TerminatePlugin succeeds.

			- It is possible that on rare occasions InitializePlugin will be
			called, then the plugin will be unloaded before TerminatePlugin
			gets called. The plugin should check for this on
			DLL_PROCESS_DETACH, and call TerminatePlugin itself.
	*/
	virtual BOOL WINAPI TerminatePlugin() = 0;
};

/*
	GetMPQDraftPlugin

	Exported by name from the plugin DLL. Called by MPQDraft to obtain the
	IMPQDraftPlugin interface of the plugin.

	It's declared here as C, not C++, so a definition with or without
	extern "C" has the same name. Older versions of MPQDraft only find it
	under its plain name, "GetMPQDraftPlugin", while compilers name a C
	function with WINAPI "GetMPQDraftPlugin@4" or "_GetMPQDraftPlugin@4".
	So it's exported with a .def file, which has, under EXPORTS:
	  GetMPQDraftPlugin=GetMPQDraftPlugin@4    (MinGW)
	  GetMPQDraftPlugin                        (Visual C++)
	A plugin that has GetMPQDraftPlugin2 too leaves that out of the .def
	file, as its declaration exports it.

	Returns TRUE on success, and FALSE on failure.

	Parameters:
		lppMPQDraftPlugin [out] - A pointer to a pointer that will hold the
		IMPQDraftPlugin. The plugin must set this to point to the plugin's
		IMPQDraftPlugin interface.

	Behavior:
		- GetMPQDraftPlugin will only be called once, so it isn't necessary
		to instantiate an IMPQDraftPlugin for each call. A single global
		IMPQDraftPlugin is sufficient.
*/
MPQDRAFT_EXTERN_C BOOL WINAPI GetMPQDraftPlugin(IMPQDraftPlugin **lppMPQDraftPlugin);

#endif // #ifdef __cplusplus

/*
	- NEW-STYLE PLUGINS -

	New-style plugins export GetMPQDraftPlugin2 instead of GetMPQDraftPlugin,
	and describe themselves with the MPQDRAFTPLUGIN2 structure instead of the
	IMPQDraftPlugin interface. These are plain C structures of function
	pointers, so plugins can be written in any language that can make a
	32-bit Windows DLL, without depending on how a C++ compiler lays out its
	classes. This header can be used from both C and C++.

	The structures will grow in later versions of MPQDraft, by adding new
	function pointers at the end. Each starts with cbSize, the size of the
	structure as its creator knows it, which tells the other side which
	functions are there. A plugin built for an older version of MPQDraft
	keeps working in newer ones, and the plugin can check the server's cbSize
	before using a function added later.

	Old versions of MPQDraft only look for GetMPQDraftPlugin, so they refuse
	a plugin that only exports GetMPQDraftPlugin2. A plugin may export both,
	to also work with old versions. MPQDraft then uses GetMPQDraftPlugin2.

	The functions mean the same as their counterparts in IMPQDraftPlugin and
	IMPQDraftServer, except where described below. All text, including names
	and file names, is in UTF-8 rather than the system code page. MPQDraft
	refuses file names that the system code page can't represent, as the
	games can't open them. Configure is left out on purpose: new-style
	plugins describe their settings as data, and MPQDraft draws them.

	New-style plugins don't choose a plugin ID, so they have no Identify.
	MPQDraft numbers the plugins itself, and gives each plugin its own
	MPQDRAFTSERVER2 in the game, which only finds that plugin's modules.
	Module IDs only need to be unique within the plugin.

	- WHEN AND WHERE NEW-STYLE PLUGINS ARE CALLED -
	A new-style plugin is loaded in two places, which MPQDRAFTHOST2::dwWhere
	tells apart: outside the game, which is in MPQDraft itself (or the
	command line version) or in a SEMPQ, and in the game. Each is a separate
	process, so nothing the plugin keeps in memory in one is seen by the
	other.

	In MPQDraft, GetMPQDraftPlugin2, CanPatchExecutable, CheckReady and
	GetModules are called on MPQDraft's main thread, one at a time, and the
	plugin may be asked several times. MPQDraft may load a plugin without
	calling anything but GetMPQDraftPlugin2, and may unload it at any time
	when none of its functions is running.

	Each time the game is about to be started, CanPatchExecutable and then
	PrepareGame are called in the program that starts it, before the game's
	process exists. In MPQDraft that's after CheckReady, and on its main
	thread too. A SEMPQ loads its plugins only for these calls, with
	GetMPQDraftPlugin2 first, and nothing else is called in it.

	In the game, MPQDraft calls, in order:
	  1. GetMPQDraftPlugin2, then InitializePlugin, on the game's main
	     thread, before any of the game's own code runs, not even its C
	     runtime's start-up. The DLLs the game imports, such as Storm.dll,
	     have been initialized, and the patch MPQs are open. The plugins are
	     called in the order they're loaded, so a plugin's InitializePlugin
	     returns before the next plugin's DLL is loaded. This is the earliest
	     point a plugin can act, and the game can't start until it returns,
	     so a plugin mustn't wait there for anything the game does. The
	     calls below are for later points, and later versions may add more,
	     without changing this one.
	  2. OnMPQChange, each time an MPQ opens or closes, on the thread that
	     opened or closed it.
	  3. OnGameWindow, once, when the game's first window is shown, on the
	     thread that showed it. Depending on the game, this is before or
	     after it opens its MPQs.
	  4. OnGameExit, on whichever thread calls ExitProcess, once.
	The plugin is never unloaded from the game.

	There's no call for when the game has opened all of its MPQs, as
	nothing tells MPQDraft that a game is done opening them: a game may
	open one, read from it, and then open more. A plugin that needs one of
	the game's files waits for it in OnMPQChange instead. Each time an MPQ
	opens, it looks at the MPQ's name, or asks ReadMPQFile whether that
	MPQ has the file. The game reads a file from the MPQ with the highest
	priority that has it, so if several may have it, the plugin reads it
	again when a later one with a higher priority does.

	- WHICH PROCESSES PLUGINS ARE LOADED IN -
	A game isn't always one process. Some are started through a launcher,
	a program of its own that starts the game's, and some start their own
	program a second time. MPQDraft follows the processes that the one it
	started starts in turn, and loads the plugins, as it does the patch
	MPQs, in each process that runs the game's program, which is
	MPQDRAFTSERVER2::lpszTargetPath, and in no other:
	  - Not in a launcher, nor in any other program the game starts.
	  - For a game MPQDraft knows to start itself again at once, such as
	    Diablo, not in that first process.
	  - If the game starts its own program again later, the plugins are
	    loaded in the new process too, from the beginning: GetMPQDraftPlugin2
	    and InitializePlugin are called there, and nothing the plugin kept
	    in memory in the earlier process is there. The earlier process may
	    go on running, with its own copy of the plugin, and OnGameExit is
	    called in each as it exits.
	A plugin that should only act once, or not in a game that was started
	a certain way, can tell from MPQDRAFTSERVER2's nProcessDepth,
	nEarlierGameProcesses and lpszParentPath.

	MPQDraft only follows processes started with CreateProcessA. One started
	another way, such as with CreateProcessW or ShellExecute, isn't
	followed, so the plugins aren't loaded in it, nor in what it starts.
	When MPQDraft is set not to follow processes at all, the plugins are
	loaded in the one it starts, whichever program that is.

	If a plugin crashes in the game during GetMPQDraftPlugin2 or one of the
	calls above, that is, an exception such as an access violation leaves
	the call without the plugin handling it, MPQDraft ends the game, and
	reports the plugin, the call, the exception's code and where it
	happened as an error, as if the plugin had with MPQDRAFTSERVER2::Report.
	The same goes for an old-style plugin's GetMPQDraftPlugin and
	InitializePlugin. Exceptions a plugin handles inside the call are its
	own business. A crash nothing handles elsewhere in the game, such as in
	a plugin's own hooks or threads, is reported too, under the plugin whose
	DLL it happened in, if it's one, and ends the game, unless the game has
	set an unhandled exception filter of its own. The details of each crash,
	with the registers and the call stack, are kept in a log in the
	temporary folder, which the report names.

	- DEBUGGING A PLUGIN IN THE GAME -
	The game is started by MPQDraft, so a debugger can't start it, and by
	the time one is attached, InitializePlugin has mostly returned. Started
	from the command line with "patch --wait-for-debugger", the game
	instead waits, in each process the plugins are loaded in, until a
	debugger has attached, and then stops in it with a breakpoint, in
	MPQDraft's own DLL, on the thread that's about to load the plugins.
	No plugin's DLL is loaded in the game yet, so a breakpoint in the
	plugin has to be one the debugger sets as the DLL loads. The plugin
	has been loaded in the command line's own process before that, for
	CanPatchExecutable, CheckReady and PrepareGame, which is another
	process to attach to.

	MPQDRAFTSERVER2 can be used from any thread in the game, including
	threads the plugin starts, from InitializePlugin until the game exits.
	MPQDRAFTREADINESS2 can only be used during CheckReady, on its thread.

	- PLUGIN DESCRIPTION -

	Every new-style plugin has a description, which tells MPQDraft what the
	plugin is without running any of its code. MPQDraft refuses a new-style
	plugin without one. It's a resource of type RCDATA named
	MPQDRAFT_PLUGIN in the plugin's DLL, which an .rc file can add from a
	text file:

		MPQDRAFT_PLUGIN RCDATA "plugin.ini"

	The text is UTF-8, at most 64 KB, with one "key=value" on each line:

		; Lines starting with ';' or '#' are comments
		id=com.example.stargraft
		name=StarGraft
		version=1.2.0
		author=Example Author
		description=Replaces unit graphics
		games=starcraft,diablo2
		mpqdraft=20261201

	id: Required. Tells plugins apart, so it must not change between
	versions of the plugin, and must not be the same as another plugin's.
	Starting it with a domain name you own, backwards, is one way. Lower-case
	English letters, digits, and after the first character, '.', '-' and
	'_'. At most 64 characters. MPQDraft won't use two plugins with the same
	ID together, such as two versions of the same plugin.

	name: Required. Shown to the user. At most 255 bytes.

	version, author, description: Optional, shown to the user.

	games: Optional. The games the plugin is for, separated by commas, by
	the names the command line uses for them, such as "starcraft". Without
	it, the plugin is for any game. MPQDraft won't use the plugin with
	another game it knows, and shows it greyed out in the wizards. Reign of
	Chaos and The Frozen Throne share War3.exe, so when it's War3.exe that
	is patched, a plugin for either can be used. Unless the user chooses
	the game from MPQDraft's list, it's guessed from the program's file
	name, and other programs may have the same name as a game's, such as
	Game.exe, which is Diablo II's. A plugin that only works with some
	programs or versions refuses the others in CanPatchExecutable.

	mpqdraft: Optional. The oldest version of MPQDraft the plugin works with,
	as YYYYMMDD. Older versions refuse the plugin without running it, and
	say it needs a later MPQDraft, whatever else they don't know in the
	description.

	after, needs, conflicts: Optional. Other plugins, by their IDs,
	separated by commas, such as "needs=com.example.library":
	  after: This plugin is loaded after those plugins, if they're used
	  too. Without it, plugins are loaded in the order the user has them
	  in. It doesn't ask for them to be used.
	  needs: The plugin only works with those plugins. MPQDraft won't use
	  it without them, and loads it after them.
	  conflicts: The plugin doesn't work with those plugins. MPQDraft won't
	  use it together with any of them. Only one of two plugins need say so.
	The order plugins are loaded in is the order their InitializePlugin is
	called in, the order they're listed in for each other in
	MPQDRAFTSERVER2 and MPQDRAFTREADINESS2, and, for hooks made in
	InitializePlugin, the opposite of the order their hooks are called in.
	An old-style plugin is named by the number it gives in Identify, as
	"0x" and eight hexadecimal digits in lower case, such as "0x1a2b3c4d".
	It can't say anything of other plugins itself. MPQDraft won't use
	plugins together that each have to be loaded after the other.

	Spaces around keys and values are ignored. Each key may only be given
	once, and keys this version of MPQDraft doesn't know of are skipped, so
	later versions can add more.

	- TRANSLATED DESCRIPTIONS -
	The texts shown to the user can be given in other languages as well, by
	adding '.' and a language to the key:

		name=Unit graphics
		name.sv=Enhetsgrafik
		description=Replaces unit graphics
		description.sv=Byter ut enheternas grafik
		description.zh-TW=...

	The language is a tag as in MPQDRAFTHOST2::szLanguage, such as "sv",
	"ko" or "zh-TW", in any letter case: two or three letters, and then
	parts of letters and digits, each after a '-'. A key with something
	else after its '.' isn't a translation, and is skipped if MPQDraft
	doesn't know it, as is "choice.<name>.<key>", so later versions can
	add more. MPQDraft shows each text in the
	language the plugin is told there: the translation for the whole tag if
	there is one, or else the one for the part before the first '-', so
	"zh" is used for "zh-CN" unless there's a "zh-CN" too. A translation
	with a country, such as "pt-BR", is only used for that country. Without
	either, or if the translation is empty, the text is as the key without
	a language gives it, which is still required where it was, and is best
	in English. Each text is looked up on its own, so not all of them need
	translating.

	What can be translated is "name" and "description", and in a setting's
	section (see PLUGIN SETTINGS), "label", "description" and each choice,
	as "choice.<name>.<language>". Nothing else can, such as "id", "version"
	and "author". A translated name is also the name the other plugins are
	given for the plugin, in MPQDRAFTPLUGININFO2, and the name its reports
	are shown under. Translations may come before or after what they
	translate.

	- PLUGIN SETTINGS -
	A plugin's settings are declared in its description, after the fields
	above, and MPQDraft shows them to the user. Each has a section of its
	own, which starts with a "[setting <name>]" line and ends at the next
	section:
		[setting mod_file]
		type=file
		label=Mod file
		description=The mod whose units to use
		required=yes
		extensions=mpq,scx

		[setting quality]
		type=choice
		label=Quality
		choice.low=Low
		choice.high=High
		default=high
	The name tells the setting apart from the plugin's others. Lower-case
	English letters, digits and '_', starting with a letter, and at most 64
	characters. A plugin may have at most 32 settings, which are shown in
	the order they're declared.
	type: Required. One of:
	  - file: A file the user chooses. MPQDraft packs it into SEMPQs, as it
	    does modules.
	  - text: A line of text.
	  - bool: Yes or no.
	  - choice: One of the choices the plugin gives.
	  - output: A file the plugin writes, such as a log, which needn't
	    exist yet. A file name alone, or a path that isn't a full path, is
	    in the folder of the game's program. MPQDraft checks, before the
	    game starts, that a folder it names exists, and warns of one when a
	    SEMPQ is made, as players' computers may not have it. It isn't
	    packed into SEMPQs.
	label: Required. Shown to the user.
	description: Optional, shown to the user as help.
	required: "yes" if the user must give a value, or "no", which is the
	default. Not for bool settings, which always have a value.
	default: Optional. The value the setting starts with: the text for text
	and output settings, "yes" or "no" for bool settings, which are
	otherwise "no", or "1" or "0", as the plugin is given them, and the name
	of one of the choices for choice settings. Not for file settings.
	extensions: For file and output settings only. The extensions of the
	files the user may choose, without the '.', separated by commas.
	Without it, any file.
	choice.<name>: For choice settings, which need at least one. The label
	of a choice, shown to the user, in the order given. The name is what
	the plugin is given, and follows the rules of setting names.
	label.<language>, description.<language>, choice.<name>.<language>:
	Optional. Those texts in another language; see TRANSLATED DESCRIPTIONS.
	The plugin is given the same names and values in every language.
	Each key may only be given once in a section. Keys MPQDraft doesn't
	know of are skipped, as are sections other than "[setting ...]", so
	later versions can add more. A plugin using a type that a version of
	MPQDraft doesn't know is refused by it, so a plugin using a type added
	later should say so with "mpqdraft".
*/

// The lowest module ID a new-style plugin's own modules can't have
#define MPQDRAFT_FIRST_RESERVED_MODULE_ID 0xFFFF0000u

// Where a new-style plugin has been loaded, in MPQDRAFTHOST2::dwWhere
#define MPQDRAFT_HOST_SETUP 1	// Outside the game: in MPQDraft itself, such as in its wizards, or in a SEMPQ that's about to start the game
#define MPQDRAFT_HOST_GAME 2	// Inside the game

/*
	MPQDRAFTHOST2
	Given to a new-style plugin's GetMPQDraftPlugin2, both in MPQDraft itself
	and in the game. It stays valid for as long as the plugin is loaded.
*/
struct MPQDRAFTHOST2
{
	// cbSize: The size of this structure, as MPQDraft knows it
	DWORD cbSize;

	// dwVersion: MPQDraft's version. Versions are dates, so this is the date
	// as a decimal number, YYYYMMDD, such as 20261112 for 2026-11-12.
	DWORD dwVersion;

	// dwWhere: MPQDRAFT_HOST_SETUP or MPQDRAFT_HOST_GAME
	DWORD dwWhere;

	// szLanguage: The language the user reads, for the plugin's own messages,
	// as a BCP 47 language tag such as "en", "sv" or "zh-CN". Plugins with
	// translations per language rather than per country can compare only
	// the part before the first '-'. It ends with a NULL within the array.
	//   - In MPQDraft, it's the language MPQDraft is shown in. It changes in
	//     place if the user picks another, so read it each time it's needed
	//     rather than keeping a copy.
	//   - In a SEMPQ, it's the Windows display language.
	//   - In the game, it's the language MPQDraft was shown in when it
	//     started the game. When that isn't known, such as when the game is
	//     started from the command line or a SEMPQ, it's the Windows display
	//     language, which then has a country, such as "en-US".
	char szLanguage[16];
};

// The size of the first version of MPQDRAFTHOST2. Later versions only add
// members after szLanguage.
#define MPQDRAFTHOST2_SIZE_V1 (offsetof(MPQDRAFTHOST2, szLanguage) + 16)

/*
	MPQDRAFTMODULE2
	A new-style plugin's data file, given by MPQDRAFTPLUGIN2::GetModules. See
	PLUGIN MODULES at the start of this file.
*/
struct MPQDRAFTMODULE2
{
	// dwModuleID: The module's ID, unique within the plugin. Must not be 0,
	// which is the plugin's own file, nor MPQDRAFT_FIRST_RESERVED_MODULE_ID
	// or above, which MPQDraft uses for the plugin's settings. MPQDraft
	// refuses a plugin whose modules share an ID, unless they're the same
	// file.
	DWORD dwModuleID;

	// szFileName: The absolute path of the file. Must end with a NULL within
	// the array.
	char szFileName[MPQDRAFT_MAX_PATH_UTF8];
};

/*
	MPQDRAFTSERVER2
	Given to a new-style plugin's InitializePlugin. Each plugin gets its own,
	which it passes back to the server's functions. It stays valid for as
	long as the game runs.
*/
struct MPQDRAFTSERVER2
{
	// cbSize: The size of this structure, as MPQDraft knows it
	DWORD cbSize;

	// GetPluginModule: Finds one of the plugin's own modules, by the ID it
	// gave in GetModules, or its own file with the ID 0. Writes the file name
	// to lpszFileName, which has room for nBufferSize chars including the
	// final NULL, and returns TRUE. Returns FALSE if there's no such module,
	// or the file name doesn't fit. A buffer of MPQDRAFT_MAX_PATH_UTF8 chars
	// is always enough.
	//   lpServer [in] - The server the plugin got in InitializePlugin
	BOOL (WINAPI *GetPluginModule)(const MPQDRAFTSERVER2 *lpServer, DWORD dwModuleID, LPSTR lpszFileName, DWORD nBufferSize);

	/*
		What the plugin is used with, as MPQDRAFTREADINESS2 tells CheckReady,
		as far as it can be known in the game. The MPQs are below. Text is
		UTF-8, and never NULL: what isn't known is an empty string. None of
		this changes while the game runs.
	*/

	// lpszGame: The game, by the name the command line uses for it, such as
	// "starcraft". It's guessed from the program's file name, so it's "" if
	// no game MPQDraft knows has a program by that name, or several do. It
	// may differ from what CheckReady was told, if the user chose the game
	// from MPQDraft's list.
	LPCSTR lpszGame;
	// lpszTargetPath: The program the plugin is running in
	LPCSTR lpszTargetPath;
	// lpszGameVersion: The program's version, from its version information,
	// such as "1.16.1.1", or "" if it has none. For a SEMPQ, it's the version
	// the player has, which CheckReady wasn't told.
	LPCSTR lpszGameVersion;
	// The selected plugins, including this one, in the order they're loaded.
	// Each entry is cbPluginInfo bytes, which may be more than
	// sizeof(MPQDRAFTPLUGININFO2) in later versions. Unlike in CheckReady,
	// old-style plugins have an empty name, as it only comes from running
	// the plugin, which would change when old-style plugins are loaded.
	DWORD nPlugins;
	DWORD cbPluginInfo;
	const MPQDRAFTPLUGININFO2 *lpPlugins;
	// The values of the plugin's settings, as CheckReady was told them, one
	// for each it declares, in the order it declares them. Each entry is
	// cbSetting bytes, which may be more than sizeof(MPQDRAFTSETTING2) in
	// later versions. A file setting's value is where the file is now, which
	// for a SEMPQ is where it was unpacked to, rather than where the user
	// chose it from.
	DWORD nSettings;
	DWORD cbSetting;
	const MPQDRAFTSETTING2 *lpSettings;

	/*
		Every MPQ open in the game that MPQDraft knows of. A file the game
		reads comes from the one with the highest priority that has it, so a
		plugin reading through Storm only sees that copy. These functions
		read each MPQ on its own, such as to merge files that several MPQs
		have.

		They're the patch MPQs, which the user chose, and those opened through
		the Storm functions MPQDraft hooks after the plugins have loaded.
		Those are mostly the game's, but a plugin or another DLL opening one
		through Storm is counted too, as MPQDraft can't tell them apart. MPQs
		the plugins open while they're being loaded aren't counted, nor are
		MPQs opened in ways MPQDraft doesn't see. In a game without Storm,
		none are open.

		The patch MPQs are open from before InitializePlugin until the game
		exits, and OnGameExit can still read them. At InitializePlugin, only
		they are open. The exception is a game that loads Storm only once it
		runs, with LoadLibrary: there, no MPQs are open at InitializePlugin,
		and the patch MPQs open when Storm is loaded, which OnMPQChange
		tells of. If the game closes all of its own MPQs, MPQDraft closes
		the patch MPQs too, and opens them again when the game opens one.

		Each MPQ has an ID, which MPQDraft gives it when it's opened, and
		doesn't give to another MPQ while the game runs. An MPQ that's closed
		and opened again gets a new ID. The functions can be called from any
		thread.

		On failure, the functions return FALSE, and GetLastError tells why:
		  - ERROR_INVALID_PARAMETER: No open MPQ has the ID, or a parameter is
		    NULL that mustn't be.
		  - ERROR_FILE_NOT_FOUND: That MPQ doesn't have the file.
		  - ERROR_INSUFFICIENT_BUFFER: The buffer is too small.
		  - Other codes: Storm couldn't read the file.
	*/

	// GetOpenMPQs: Writes the MPQs open now to lpMPQs, the highest priority
	// first, and those with the same priority in the order they were opened.
	// It's a snapshot: an MPQ may have closed by the time the plugin uses it.
	//   lpMPQs [out] - Receives up to nMaxMPQs entries, or NULL to only ask
	//   how many there are
	//   cbMPQInfo [in] - The size of each entry in lpMPQs, as the plugin knows
	//   MPQDRAFTMPQINFO2. At least MPQDRAFTMPQINFO2_SIZE_V1.
	//   lpnMPQs [out] - Receives the number of MPQs open, even if they don't
	//   fit
	// Returns TRUE if all of them were written, or lpMPQs is NULL. Returns
	// FALSE with ERROR_INSUFFICIENT_BUFFER, writing nothing, if they don't
	// fit.
	BOOL (WINAPI *GetOpenMPQs)(const MPQDRAFTSERVER2 *lpServer, MPQDRAFTMPQINFO2 *lpMPQs, DWORD cbMPQInfo, DWORD nMaxMPQs, LPDWORD lpnMPQs);
	// ReadMPQFile: Reads a file from the open MPQ dwMPQID only.
	//   lpszFileName [in] - The file's name in the MPQ, such as
	//   "unit\\terran\\marine.grp"
	//   lpBuffer [out] - Receives the file's contents, or NULL to only ask its
	//   size
	//   nBufferSize [in] - The size of lpBuffer in bytes
	//   lpnFileSize [out] - Receives the file's size in bytes, if the MPQ has
	//   the file, even if it doesn't fit
	// Returns TRUE if the MPQ has the file, and it was read into lpBuffer, or
	// lpBuffer is NULL. Nothing is written to lpBuffer if it's too small.
	BOOL (WINAPI *ReadMPQFile)(const MPQDRAFTSERVER2 *lpServer, DWORD dwMPQID, LPCSTR lpszFileName, LPVOID lpBuffer, DWORD nBufferSize, LPDWORD lpnFileSize);

	// Report: Tells MPQDraft something from inside the game, in a message in
	// UTF-8, which may have several lines. It's the plugin's log, and its
	// way to tell the user why the game ended.
	//   dwSeverity [in] - MPQDRAFT_REPORT_ERROR, MPQDRAFT_REPORT_WARNING or
	//   MPQDRAFT_REPORT_INFO. Anything else counts as an error.
	// MPQDraft, the command line or the SEMPQ that started the game gets the
	// reports of every plugin, in the order they were made, with the
	// plugin's name:
	//   - Errors are shown to the user once the game has ended, so a plugin
	//     that returns FALSE from InitializePlugin can report why, instead
	//     of showing a message of its own. An error doesn't end the game.
	//   - Warnings are shown too, by MPQDraft but not by SEMPQs, whose
	//     players aren't the mod's author. Information isn't shown in a
	//     window.
	//   - The command line prints every report when the game has ended, and
	//     writes them to a file as well with "patch --plugin-log <file>".
	//     If the game started itself again, each report there names the
	//     game's process it came from, as nEarlierGameProcesses + 1.
	// Each report is kept as soon as it's made, so those made before a crash
	// aren't lost. It can be called from any thread, from InitializePlugin
	// on, and is still kept in OnGameExit. It does nothing if lpszMessage is
	// NULL, or if whatever started the game doesn't collect reports.
	void (WINAPI *Report)(const MPQDRAFTSERVER2 *lpServer, DWORD dwSeverity, LPCSTR lpszMessage);

	// HookFunction: Makes the game call a function of the plugin's instead
	// of one a DLL exports, such as one of Storm's or Windows'. It's
	// MPQDraft's own way of hooking, which the plugin gets instead of
	// writing its own, and so that hooks from MPQDraft and several plugins
	// on the same function work together.
	//   lpszModule [in] - The DLL that exports the function, such as
	//   "Storm.dll" or "kernel32.dll". It must be loaded already.
	//   "Storm.dll" names Storm by whichever name the game has it, such as
	//   StormAE.dll in some builds of the games.
	//   lpszFunction [in] - The function's name, or its ordinal as with
	//   GetProcAddress: MAKEINTRESOURCEA(268) for Storm's SFileOpenFileEx
	//   pfnHook [in] - The plugin's function, with the same parameters and
	//   calling convention as the one it hooks, cast to FARPROC. It can only
	//   be the hook of one function.
	//   lppfnOriginal [out] - Receives the function the hook calls to carry
	//   on. It's set before the hook can be called, and never changes. Give
	//   the address of a pointer of the function's own type, cast to
	//   FARPROC *, as in (FARPROC *)&NextOpenFileEx.
	// What's hooked:
	//   - Calls through import tables, from the game's program and every
	//     DLL in the process, except MPQDraft's own
	//   - Functions looked up with GetProcAddress from then on, if the
	//     caller's own GetProcAddress is one of those calls
	//   - DLLs the game loads later with LoadLibraryA, LoadLibraryW,
	//     LoadLibraryExA or LoadLibraryExW, unless only as a data file
	//   A function reached in other ways isn't hooked, such as through a
	//   pointer the game already looked up, or a call Storm makes to itself.
	// The order, when several hook the same function: the plugin that
	// hooked it last is called first, so normally the plugin loaded last.
	// Its *lppfnOriginal is the hook made before it, and so on. The first
	// plugin's leads to MPQDraft's own hook, if it has one for that
	// function, and that to the real function. So a hook on SFileOpenFileEx
	// that passes a call on still gets the file from the patch MPQs. This
	// is also how a plugin gives the game a file of its own.
	// A plugin's hook isn't called for the plugin's own calls: what its DLL
	// imports or looks up is *lppfnOriginal. Inside the hook, call
	// *lppfnOriginal all the same. MPQDraft's own calls, as in ReadMPQFile,
	// don't go through hooks either.
	// A hook can't be removed, and can be called from any thread, and
	// while or after OnGameExit, so it must keep working until the process
	// ends. It can be made from any thread, from InitializePlugin on.
	// A hook on a function that Storm calls, such as CreateFileA or
	// ReadFile, may be called while MPQDraft holds the lock it keeps the
	// MPQs with. Such a hook mustn't wait for another thread that uses
	// the server, such as one of the plugin's own in ReadMPQFile, or the
	// game hangs. The hook may use the server itself.
	// GetProcAddress can't be hooked, as MPQDraft answers it by the module
	// that calls it, which a hook on it would hide. Hooking a function
	// covers it being looked up with GetProcAddress.
	// A crash in a hook is reported under the plugin whose DLL it was in,
	// not the plugin whose hook called it.
	// Returns FALSE on failure, with GetLastError giving:
	//   ERROR_INVALID_PARAMETER - A NULL parameter, a server that isn't the
	//   plugin's, or pfnHook already hooks another function
	//   ERROR_MOD_NOT_FOUND - The DLL isn't loaded
	//   ERROR_PROC_NOT_FOUND - The DLL has no such function
	//   ERROR_ALREADY_EXISTS - The plugin has hooked the function already
	//   ERROR_NOT_ENOUGH_MEMORY - Too many functions are hooked
	//   ERROR_NOT_SUPPORTED - The function is GetProcAddress
	BOOL (WINAPI *HookFunction)(const MPQDRAFTSERVER2 *lpServer, LPCSTR lpszModule, LPCSTR lpszFunction, FARPROC pfnHook, FARPROC *lppfnOriginal);

	// FindModule: Finds the DLL that HookFunction hooks in by the same name,
	// for the plugin to call functions of it that it doesn't hook. So
	// "Storm.dll" gives Storm by whichever name the game has it, such as
	// StormAE.dll, which GetModuleHandle("Storm.dll") doesn't find.
	// GetProcAddress on it gives the functions as the game calls them,
	// through the hooks on them. It can be called from any thread.
	//   lpszModule [in] - As for HookFunction
	// Returns the DLL, or NULL on failure, with GetLastError giving:
	//   ERROR_INVALID_PARAMETER - lpszModule is NULL, or the server isn't
	//   the plugin's
	//   ERROR_MOD_NOT_FOUND - The DLL isn't loaded
	HMODULE (WINAPI *FindModule)(const MPQDRAFTSERVER2 *lpServer, LPCSTR lpszModule);

	/*
		Interfaces, which let plugins use each other. A plugin provides
		something of its own for the others, mostly a structure of function
		pointers, and they ask MPQDraft for it by the plugin's ID. So one
		plugin can do a job for several others, and they find it without
		knowing its file name, and whether it's used at all.

		MPQDraft only passes the pointer on. What it points to is between the
		two plugins, and so is every call made through it: MPQDraft isn't
		told of them. If a plugin crashes in a function another plugin
		called, during a call MPQDraft made to that one, the report names the
		plugin MPQDraft called, and the file the crash was in.
	*/

	// ProvideInterface: Offers the other plugins an interface of this
	// plugin's, which they get with GetPluginInterface.
	//   dwVersion [in] - The plugin's own number for what lpInterface points
	//   to, which the others ask for. A plugin that changes its interface so
	//   that those using it would break gives the new one another number,
	//   and can go on providing the old one beside it.
	//   lpInterface [in] - What the others get. A structure that starts with
	//   its own size can grow as MPQDraft's do, without a new number.
	// An interface can't be taken back or replaced, and the other plugins
	// may use it from any thread, and while or after OnGameExit, so it must
	// keep working until the process ends. A plugin can provide at most 32.
	// It's best done in InitializePlugin, as the plugins loaded later can
	// then get it in theirs. It can be called from any thread.
	// Returns FALSE on failure, with GetLastError giving:
	//   ERROR_INVALID_PARAMETER - lpInterface is NULL, or the server isn't
	//   the plugin's
	//   ERROR_ALREADY_EXISTS - The plugin has provided that version already
	//   ERROR_NOT_ENOUGH_MEMORY - The plugin has provided too many
	BOOL (WINAPI *ProvideInterface)(const MPQDRAFTSERVER2 *lpServer, DWORD dwVersion, void *lpInterface);

	// GetPluginInterface: Gets what another plugin gave ProvideInterface.
	//   lpszPluginID [in] - The other plugin's ID, from its description, as
	//   in MPQDRAFTPLUGININFO2::lpszID
	//   dwVersion [in] - The version to get, which has to be one the plugin
	//   provided: no other version is given in its place
	// A plugin is loaded after those its description lists under "needs" or
	// "after", so it can get their interfaces in InitializePlugin: "needs"
	// if it can't do without the other plugin, and "after" if it can. What
	// a plugin loaded later provides can be got once that plugin has
	// provided it, such as in OnMPQChange or OnGameWindow. It can be called
	// from any thread.
	// Returns the pointer the other plugin gave, or NULL on failure, with
	// GetLastError giving:
	//   ERROR_INVALID_PARAMETER - lpszPluginID is NULL, or the server isn't
	//   the plugin's
	//   ERROR_MOD_NOT_FOUND - No new-style plugin with that ID is used.
	//   Old-style plugins can't provide interfaces.
	//   ERROR_NOT_FOUND - The plugin is used, but hasn't provided that
	//   version, or not yet
	void *(WINAPI *GetPluginInterface)(const MPQDRAFTSERVER2 *lpServer, LPCSTR lpszPluginID, DWORD dwVersion);

	/*
		Where this process is among those the game was started through; see
		WHICH PROCESSES PLUGINS ARE LOADED IN. None of this changes while the
		game runs.
	*/

	// nProcessDepth: How many processes there are between MPQDraft, or the
	// SEMPQ, and this one: 0 if MPQDraft started this process itself, 1 if
	// a process that MPQDraft started did, such as a launcher, and so on.
	DWORD nProcessDepth;
	// nEarlierGameProcesses: How many of those processes the plugins were
	// loaded in as well, as they ran the game's program too. 0 the first
	// time the plugin is loaded, and more if the game has started itself
	// again since. The plugin's copies in those processes may still be
	// running.
	DWORD nEarlierGameProcesses;
	// lpszParentPath: The program that started this process, or "" if
	// MPQDraft or the SEMPQ did. In UTF-8, and never NULL.
	LPCSTR lpszParentPath;
};

// The size of the first version of MPQDRAFTSERVER2. Later versions only add
// members after lpszParentPath, so a plugin should check the server's
// cbSize before using one of those.
#define MPQDRAFTSERVER2_SIZE_V1 (offsetof(MPQDRAFTSERVER2, lpszParentPath) + sizeof(void *))

// How an open MPQ was opened, in MPQDRAFTMPQINFO2::dwKind
#define MPQDRAFT_MPQ_PATCH 1		// One of the patch MPQs, which MPQDraft opened
#define MPQDRAFT_MPQ_FILE 2			// From a file, with SFileOpenArchive
#define MPQDRAFT_MPQ_IN_MPQ 3		// From a file inside an open MPQ, with SFileOpenFileAsArchive
#define MPQDRAFT_MPQ_PATH 4			// With SFileOpenPathAsArchive

// MPQDRAFTMPQINFO2::dwPatchIndex for an MPQ that isn't a patch MPQ
#define MPQDRAFT_NOT_A_PATCH_MPQ 0xFFFFFFFFu

/*
	MPQDRAFTMPQINFO2
	One of the MPQs open in the game, from MPQDRAFTSERVER2::GetOpenMPQs. Text
	is UTF-8.
*/
struct MPQDRAFTMPQINFO2
{
	// dwMPQID: Tells the MPQ apart from the others, for ReadMPQFile. Never 0.
	DWORD dwMPQID;
	// dwKind: How it was opened, one of MPQDRAFT_MPQ_*. Later versions may
	// add kinds.
	DWORD dwKind;
	// dwPriority: The priority it was opened with. When several MPQs have a
	// file, the game reads it from the one with the highest priority.
	DWORD dwPriority;
	// dwPatchIndex: For a patch MPQ, its place among them, from 0 for the
	// lowest priority, in the order given to CheckReady. Otherwise
	// MPQDRAFT_NOT_A_PATCH_MPQ.
	DWORD dwPatchIndex;
	// hMPQ: Storm's handle for it, which the game uses, and which Storm's
	// SFileGetFileArchive gives for a file read from it. So a plugin can
	// tell which MPQ a file the game opened came from. Only valid while
	// it's open. Plugins read it through ReadMPQFile, not with this.
	HANDLE hMPQ;
	// szFileName: What it was opened by: the path of a patch MPQ or one
	// opened from a file or path, or the name inside another MPQ of one
	// opened from there. Ends with a NULL within the array.
	char szFileName[MPQDRAFT_MAX_PATH_UTF8];
};

// The size of the first version of MPQDRAFTMPQINFO2. Later versions only add
// members after szFileName.
#define MPQDRAFTMPQINFO2_SIZE_V1 (offsetof(MPQDRAFTMPQINFO2, szFileName) + MPQDRAFT_MAX_PATH_UTF8)

/*
	MPQDRAFTPLUGININFO2
	One of the plugins selected along with a plugin, in
	MPQDRAFTREADINESS2::lpPlugins and MPQDRAFTSERVER2::lpPlugins. Text is
	UTF-8, and never NULL: what isn't known is an empty string.
*/
struct MPQDRAFTPLUGININFO2
{
	LPCSTR lpszID;       // The ID from its description, or "" for an old-style plugin
	LPCSTR lpszName;
	LPCSTR lpszVersion;  // From its description, or "" if it gives none
};

/*
	MPQDRAFTSETTING2
	The value of one of a plugin's settings, which the plugin declares in its
	description (see PLUGIN SETTINGS). Text is UTF-8, and never NULL. The
	value depends on the setting's type:
	  - file: The file's full path, or "" if none was chosen
	  - text: The text, on one line, which may be ""
	  - bool: "1" for yes, or "0" for no, not "yes" or "no"
	  - choice: The name of the chosen choice, or "" if none was chosen
	  - output: The file's full path, in the game's folder unless one was
	    given, or "" if none was chosen. In CheckReady when a SEMPQ is
	    made, it's as given, as the game's folder is the players'.
	A required setting is never "". MPQDraft checks the values before the
	plugin is told them: that files exist and have one of the extensions
	given, and that choices are among those given.
*/
struct MPQDRAFTSETTING2
{
	LPCSTR lpszName;   // The name from the "[setting <name>]" line
	LPCSTR lpszValue;
};

// What a readiness check is for, in MPQDRAFTREADINESS2::dwFlags
#define MPQDRAFT_READY_SEMPQ 0x1	// Creating a SEMPQ, rather than starting the game now
#define MPQDRAFT_READY_NO_UI 0x2	// From the command line, so the plugin mustn't show any windows

// How serious a report is, for MPQDRAFTREADINESS2::Report,
// MPQDRAFTSERVER2::Report and MPQDRAFTLAUNCH2::Report, which is as in the game
#define MPQDRAFT_REPORT_ERROR 1		// In CheckReady, stops the game from starting, or the SEMPQ from being made. In the game, shown to the user when the game has ended.
#define MPQDRAFT_REPORT_WARNING 2	// In CheckReady, shown to the user, who can choose to go on. In the game, only kept.
#define MPQDRAFT_REPORT_INFO 3		// Only in the game and in PrepareGame: something for the plugin's log. In CheckReady, it counts as an error, as anything else does.

/*
	MPQDRAFTREADINESS2
	What MPQDRAFTPLUGIN2::CheckReady is given: what's about to be patched,
	and a way to report problems. Only valid during the call. Text is UTF-8,
	and never NULL: what isn't known is an empty string.

	MPQDraft can't read files inside the MPQs here. A plugin that needs to
	check what's in them should do so in the game, in InitializePlugin,
	where the patch MPQs are open and it can read them through the game's
	own Storm.dll, or one by one with MPQDRAFTSERVER2::ReadMPQFile, and
	stop the game with its own message if something is wrong.
*/
struct MPQDRAFTREADINESS2
{
	// cbSize: The size of this structure, as MPQDraft knows it. Check it
	// before using a member added after the first version.
	DWORD cbSize;

	// dwFlags: MPQDRAFT_READY_SEMPQ and MPQDRAFT_READY_NO_UI
	DWORD dwFlags;

	// lpszGame: The game, by the name the command line uses for it, such as
	// "starcraft", or "" if it isn't one MPQDraft knows.
	LPCSTR lpszGame;

	// lpszTargetPath: The game's program. For a SEMPQ, it's the copy
	// installed on this computer, which may not be the version players
	// have, or "" if there's none.
	LPCSTR lpszTargetPath;

	// lpszGameVersion: The program's version, from its version information,
	// such as "1.16.1.1", or "" if it has none.
	LPCSTR lpszGameVersion;

	// The selected MPQs, the one with the lowest priority first
	DWORD nMPQs;
	const LPCSTR *lplpszMPQs;

	// The selected plugins, including this one, in the order they're loaded.
	// Each entry is cbPluginInfo bytes, which may be more than
	// sizeof(MPQDRAFTPLUGININFO2) in later versions.
	DWORD nPlugins;
	DWORD cbPluginInfo;
	const MPQDRAFTPLUGININFO2 *lpPlugins;

	// Report: Tells the user about a problem, in a message in UTF-8. May be
	// called any number of times. dwSeverity is MPQDRAFT_REPORT_ERROR or
	// MPQDRAFT_REPORT_WARNING; anything else counts as an error.
	//   lpContext [in] - The structure the plugin was given
	void (WINAPI *Report)(const MPQDRAFTREADINESS2 *lpContext, DWORD dwSeverity, LPCSTR lpszMessage);
	// The values of the plugin's settings, one for each it declares, in the
	// order it declares them. Each entry is cbSetting bytes, which may be
	// more than sizeof(MPQDRAFTSETTING2) in later versions.
	DWORD nSettings;
	DWORD cbSetting;
	const MPQDRAFTSETTING2 *lpSettings;
};

// The size of the first version of MPQDRAFTREADINESS2
#define MPQDRAFTREADINESS2_SIZE_V1 (offsetof(MPQDRAFTREADINESS2, lpSettings) + sizeof(void *))

/*
	MPQDRAFTLAUNCH2
	What MPQDRAFTPLUGIN2::PrepareGame is given: what the game is about to be
	started with, where the plugin's files are, and a way to report
	problems. Only valid during the call. Text is UTF-8, and never NULL:
	what isn't known is an empty string.
*/
struct MPQDRAFTLAUNCH2
{
	// cbSize: The size of this structure, as MPQDraft knows it. Check it
	// before using a member added after the first version.
	DWORD cbSize;

	// lpszGame, lpszTargetPath, lpszGameVersion: As MPQDRAFTSERVER2 will
	// have them in the game: the game, by the name the command line uses
	// for it, guessed from the program's file name, the game's program, and
	// its version. If a launcher starts the game, this is still the game's
	// program, where the plugins will be loaded, and not the launcher.
	LPCSTR lpszGame;
	LPCSTR lpszTargetPath;
	LPCSTR lpszGameVersion;

	// The patch MPQs, the one with the lowest priority first, as files on
	// disk. A SEMPQ's own MPQ is the SEMPQ's file.
	DWORD nMPQs;
	const LPCSTR *lplpszMPQs;

	// The selected plugins, including this one, in the order they're loaded,
	// as MPQDRAFTSERVER2 will have them in the game. Each entry is
	// cbPluginInfo bytes.
	DWORD nPlugins;
	DWORD cbPluginInfo;
	const MPQDRAFTPLUGININFO2 *lpPlugins;

	// The values of the plugin's settings, as MPQDRAFTSERVER2 will have
	// them in the game. Each entry is cbSetting bytes.
	DWORD nSettings;
	DWORD cbSetting;
	const MPQDRAFTSETTING2 *lpSettings;

	// GetPluginModule: As MPQDRAFTSERVER2::GetPluginModule, and gives the
	// same files as it will in the game. For a SEMPQ, they're unpacked
	// already.
	//   lpLaunch [in] - The structure the plugin was given
	BOOL (WINAPI *GetPluginModule)(const MPQDRAFTLAUNCH2 *lpLaunch, DWORD dwModuleID, LPSTR lpszFileName, DWORD nBufferSize);

	// Report: As MPQDRAFTSERVER2::Report: the errors are shown to the user
	// once the game has ended, or straight away if the plugin stops it from
	// starting, and the rest is kept.
	//   lpLaunch [in] - The structure the plugin was given
	void (WINAPI *Report)(const MPQDRAFTLAUNCH2 *lpLaunch, DWORD dwSeverity, LPCSTR lpszMessage);
};

// The size of the first version of MPQDRAFTLAUNCH2
#define MPQDRAFTLAUNCH2_SIZE_V1 (offsetof(MPQDRAFTLAUNCH2, Report) + sizeof(void *))

/*
	MPQDRAFTCALL2
	What MPQDRAFTPLUGIN2::CanPatchExecutable and GetModules are given, for
	the plugin to say why it returns FALSE. Only valid during the call.
*/
struct MPQDRAFTCALL2
{
	// cbSize: The size of this structure, as MPQDraft knows it. Check it
	// before using a member added after the first version.
	DWORD cbSize;

	// Report: Says why the call fails, in a message in UTF-8, such as
	// "AxeGraft Patcher only works with StarCraft 1.16.1". The errors
	// reported in a call that returns FALSE are shown to the user, in the
	// wizards, on the command line and when a SEMPQ starts the game. For
	// now, MPQDraft ignores warnings and information, and errors reported in
	// a call that returns TRUE. A call that returns FALSE without
	// reporting an error gets a message of MPQDraft's own.
	//   lpCall [in] - The structure the plugin was given
	void (WINAPI *Report)(const MPQDRAFTCALL2 *lpCall, DWORD dwSeverity, LPCSTR lpszMessage);
};

// The size of the first version of MPQDRAFTCALL2
#define MPQDRAFTCALL2_SIZE_V1 (offsetof(MPQDRAFTCALL2, Report) + sizeof(void *))

/*
	MPQDRAFTPLUGIN2
	A new-style plugin's functions. Functions marked optional may be NULL.
	MPQDraft refuses a plugin whose cbSize is smaller than
	MPQDRAFTPLUGIN2_SIZE_V1, or that leaves out a function that isn't
	optional. MPQDraft never reads beyond cbSize, and treats functions it
	knows of beyond it as NULL.
*/
struct MPQDRAFTPLUGIN2
{
	// cbSize: The size of this structure, as the plugin knows it
	DWORD cbSize;

	// CanPatchExecutable: Optional. As IMPQDraftPlugin::CanPatchExecutable,
	// except that the plugin says why it returns FALSE with lpCall->Report.
	// If NULL, the plugin is offered for every game.
	// It's also called each time the game is about to be started, in the
	// program that starts it, with the game's program as it will be in
	// MPQDRAFTSERVER2::lpszTargetPath. So it's asked about the copy of the
	// game a SEMPQ's player has, which may be another version than the one
	// the SEMPQ's author had, and which the wizard wasn't asked about. If
	// any plugin returns FALSE then, the game isn't started, and no plugin's
	// PrepareGame is called. So a plugin that's only for some versions of a
	// game should say so here, and report which as an error. Old-style
	// plugins aren't asked then.
	BOOL (WINAPI *CanPatchExecutable)(const MPQDRAFTCALL2 *lpCall, LPCSTR lpszEXEFileName);

	// CheckReady: Optional. Called when the user is about to start the game
	// or make a SEMPQ, in MPQDraft itself, to check that the plugin can be
	// used with what's selected, and is set up. The plugin tells the user
	// about any problems with lpContext->Report. It's ready unless it
	// reports an error. If NULL, the plugin is always ready.
	void (WINAPI *CheckReady)(const MPQDRAFTREADINESS2 *lpContext);

	// GetModules: Optional. Gets the plugin's data files, as described under
	// PLUGIN MODULES and IMPQDraftPlugin::GetModules. If NULL, the plugin has
	// no modules. In the game, a SEMPQ's modules are unpacked under the same
	// file names, each plugin's into a folder of its own, and the plugin's DLL
	// is loaded so that DLLs it imports are looked for beside it first. A
	// plugin can ship DLLs of its own by giving them as modules, from the
	// same folder as itself, with names unique within the plugin.
	// That folder is deleted when the game ends, so a plugin mustn't keep
	// what it writes beside its DLL or its modules. Files to keep belong
	// under the user's application data folder, as the game's own folder
	// often can't be written to.
	//   lpModules [out] - An array of nCapacity entries to fill, or NULL to
	//   only ask how many modules there are
	//   nCapacity [in] - How many entries lpModules has room for
	//   lpnModules [out] - Receives how many modules the plugin has, even if
	//   they don't fit
	// Returns TRUE when lpModules is NULL, as GetOpenMPQs does. Otherwise
	// returns FALSE if the plugin has more modules than nCapacity, without
	// writing more than nCapacity entries, or if it can't give its modules,
	// having reported why with lpCall->Report. It may be asked how many at
	// any time, such
	// as each time the user changes which plugins are selected. MPQDraft
	// refuses the modules if any has the ID 0, or a file name that doesn't end
	// within its array.
	BOOL (WINAPI *GetModules)(const MPQDRAFTCALL2 *lpCall, MPQDRAFTMODULE2 *lpModules, DWORD nCapacity, LPDWORD lpnModules);

	// InitializePlugin: As IMPQDraftPlugin::InitializePlugin, except that it
	// gets an MPQDRAFTSERVER2. Returning FALSE stops the game. MPQDraft then
	// closes the game without showing an error of its own in it, so the
	// plugin should tell the user why before returning FALSE, by reporting
	// an error with the server's Report, which MPQDraft or the SEMPQ then
	// shows in place of saying that the game didn't start. The
	// patch MPQs are open by then, so the plugin can read them through the
	// game's Storm.dll, or one by one through the server, such as to check
	// that a mod has what it needs.
	BOOL (WINAPI *InitializePlugin)(const MPQDRAFTSERVER2 *lpMPQDraftServer);

	// OnGameExit: Optional. Called once when the game exits normally, for
	// the plugin to save settings, flush logs and the like. Unlike
	// IMPQDraftPlugin::TerminatePlugin, it doesn't unload anything:
	//   - It's called from MPQDraft's hook of ExitProcess, before the real
	//     ExitProcess, so before any DLL gets DLL_PROCESS_DETACH, and not
	//     under the loader lock. Every DLL is still intact.
	//   - Other threads may still be running, and may call functions the
	//     plugin has hooked, both during and after OnGameExit. The plugin
	//     must not remove its hooks, and must not free anything its hooks
	//     use. The plugin DLL is never unloaded.
	//   - It's not called if the game crashes, is ended with
	//     TerminateProcess (as by Task Manager), or ends in a way that
	//     bypasses MPQDraft's hook, so don't rely on it for anything that
	//     must happen.
	//   - The game exits right after, so don't wait for other threads.
	// So a log is best written out line by line, flushing each, rather than
	// closed here: a hook may still write to it, and it's kept if the game
	// crashes.
	void (WINAPI *OnGameExit)(void);

	// OnMPQChange: Optional. Called in the game when one of the MPQs
	// MPQDRAFTSERVER2::GetOpenMPQs lists opens or closes, so the plugin
	// doesn't have to hook Storm itself.
	//   dwChange [in] - MPQDRAFT_MPQ_OPENED, MPQDRAFT_MPQ_CLOSING or
	//   MPQDRAFT_MPQ_CLOSED
	//   lpMPQ [in] - The MPQ, as GetOpenMPQs would give it. Only valid
	//   during the call. Its ID is the one GetOpenMPQs gives while it's open.
	// It's called with MPQDRAFT_MPQ_OPENED after the MPQ has opened, when
	// GetOpenMPQs lists it and ReadMPQFile can read it. When it closes,
	// it's called with MPQDRAFT_MPQ_CLOSING before, when it can still be
	// read, so the plugin can stop using what it read from it, and with
	// MPQDRAFT_MPQ_CLOSED after, when it can't. If Storm then fails to close
	// it, MPQDRAFT_MPQ_CLOSED isn't called, and it stays open.
	//   - It's called on the thread that opened or closed the MPQ, mostly
	//     one of the game's, which waits until every plugin has returned,
	//     so be quick. Several threads may call it at once. MPQDraft holds
	//     no lock of its own then, so the plugin may use the server.
	//   - It isn't called for the patch MPQs that are open when the plugins
	//     start, as GetOpenMPQs already lists them in InitializePlugin, nor
	//     for MPQs that close as the game exits.
	//   - When the game closes the last of its own MPQs, the patch MPQs
	//     close too, after it, and are told of after it, both as closing
	//     and as closed. When the game opens one again, the patch MPQs
	//     open first, and are told of before it.
	//   - If the plugin opens or closes an MPQ through Storm here, it's
	//     called again, for that MPQ, before the first call returns. The
	//     other plugins are told of it once each has been told of the
	//     first, so each is told of the changes in the order they happened.
	//   - If a hook opens or closes an MPQ while MPQDraft holds its lock,
	//     as in a hook on a function Storm calls, it's called once MPQDraft
	//     has released it, after the hook has returned. An MPQ closed so
	//     has closed by the time the plugin is told it's closing.
	// The plugins are called in the order they're loaded.
	void (WINAPI *OnMPQChange)(DWORD dwChange, const MPQDRAFTMPQINFO2 *lpMPQ);

	// OnGameWindow: Optional. Called once in the game, when its first window
	// is shown, for what InitializePlugin is too early for: the game's own
	// code has run by then, and the plugin doesn't have to start a thread to
	// wait for it.
	//   hWnd [in] - The window
	// The window is the first one that's a top-level window, so neither a
	// child of another window nor a message-only window, and is visible.
	// MPQDraft sees a window that's visible when CreateWindowEx creates it,
	// or that ShowWindow shows. A game that shows its first window in
	// another way isn't seen to, so the call then comes for a later window,
	// or never.
	//   - It's called on the thread that created or showed the window, which
	//     is mostly the thread that handles its messages, before
	//     CreateWindowEx or ShowWindow returns to the game. The game waits
	//     until every plugin has returned, and may not have kept the
	//     window's handle yet. MPQDraft holds no lock of its own then, so
	//     the plugin may use the server.
	//   - Whether the game has opened its MPQs by then depends on the game.
	//     GetOpenMPQs tells which are open, and OnMPQChange of those that
	//     open later.
	//   - Windows shown before every plugin has loaded don't count, so one
	//     that a plugin shows in InitializePlugin isn't taken for the game's.
	//     One that a plugin shows after that, before the game's, may be, as
	//     MPQDraft can't always tell them apart.
	//   - It's the first window, whatever it's for, such as a splash screen.
	//     Windows that Windows itself creates, such as message boxes and
	//     dialogs made from dialog templates, aren't seen.
	// The plugins are called in the order they're loaded.
	void (WINAPI *OnGameWindow)(HWND hWnd);

	// PrepareGame: Optional. Called each time the game is about to be
	// started, in the program that starts it, which is MPQDraft itself or a
	// SEMPQ, before the game's process exists. It's for what has to be in
	// place before any of the game runs, such as files the game reads as it
	// starts, and for checking what only the player's computer can tell.
	// For a SEMPQ, CheckReady was called where the SEMPQ was made, so this
	// and CanPatchExecutable, which is called first, are the only calls on
	// the player's computer outside the game. If NULL, the plugin has
	// nothing to prepare.
	//   lpLaunch [in] - What the game is started with. Only valid during
	//   the call.
	// Returning FALSE stops the game from starting. The plugin should tell
	// the user why, by reporting an error with lpLaunch->Report first.
	//   - It's not the game's process, so nothing the plugin keeps in memory
	//     here is there in InitializePlugin. What it prepares has to be in
	//     files, or elsewhere that outlives the call.
	//   - It's called once for each start, however many processes the game
	//     then runs in, and before any launcher of the game's.
	//   - GetMPQDraftPlugin2 is called first, with MPQDRAFT_HOST_SETUP. In
	//     MPQDraft itself, the plugin is usually loaded already, and gets
	//     the same host again. A SEMPQ loads the plugin only for this call
	//     and CanPatchExecutable, and unloads it after, so a plugin mustn't
	//     leave threads or hooks behind.
	//   - Every plugin's GetMPQDraftPlugin2 and CanPatchExecutable have been
	//     called before the first plugin's PrepareGame, and it's not called
	//     if any plugin's CanPatchExecutable returned FALSE.
	//   - It's called on the thread that starts the game, which isn't
	//     always the one CheckReady is called on, and the user is waiting
	//     for the game, so be quick.
	//   - The plugins are called in the order they're loaded, and those
	//     after one that returns FALSE aren't called. Old-style plugins
	//     aren't loaded here at all.
	//   - MPQDraft doesn't catch a crash here, nor in CanPatchExecutable,
	//     as it does in the game.
	BOOL (WINAPI *PrepareGame)(const MPQDRAFTLAUNCH2 *lpLaunch);
};

// What happened to an MPQ, for MPQDRAFTPLUGIN2::OnMPQChange
#define MPQDRAFT_MPQ_OPENED 1
#define MPQDRAFT_MPQ_CLOSED 2
#define MPQDRAFT_MPQ_CLOSING 3

// The size of the first version of MPQDRAFTPLUGIN2. Later versions only add
// members after PrepareGame. A plugin built for the first version sets
// cbSize to this, and MPQDraft refuses a plugin whose cbSize is smaller.
#define MPQDRAFTPLUGIN2_SIZE_V1 (offsetof(MPQDRAFTPLUGIN2, PrepareGame) + sizeof(void *))

// The first version's layout. Plugins and games are 32-bit, so the structures
// with function pointers are only checked there.
MPQDRAFT_CHECK(MPQDraftCheckHost2, MPQDRAFTHOST2_SIZE_V1 == 28);
MPQDRAFT_CHECK(MPQDraftCheckModule2, sizeof(MPQDRAFTMODULE2) == 4 + MPQDRAFT_MAX_PATH_UTF8);
MPQDRAFT_CHECK(MPQDraftCheckMPQInfo2, MPQDRAFTMPQINFO2_SIZE_V1 == 16 + sizeof(HANDLE) + MPQDRAFT_MAX_PATH_UTF8);
#if defined(_WIN32) && !defined(_WIN64)
MPQDRAFT_CHECK(MPQDraftCheckPluginInfo2, sizeof(MPQDRAFTPLUGININFO2) == 12);
MPQDRAFT_CHECK(MPQDraftCheckReadiness2, MPQDRAFTREADINESS2_SIZE_V1 == 56);
MPQDRAFT_CHECK(MPQDraftCheckSetting2, sizeof(MPQDRAFTSETTING2) == 8);
MPQDRAFT_CHECK(MPQDraftCheckServer2, MPQDRAFTSERVER2_SIZE_V1 == 84);
MPQDRAFT_CHECK(MPQDraftCheckPlugin2, MPQDRAFTPLUGIN2_SIZE_V1 == 36);
MPQDRAFT_CHECK(MPQDraftCheckCall2, MPQDRAFTCALL2_SIZE_V1 == 8);
MPQDRAFT_CHECK(MPQDraftCheckLaunch2, MPQDRAFTLAUNCH2_SIZE_V1 == 56);
#endif

/*
	GetMPQDraftPlugin2

	Exported by name from a new-style plugin's DLL. It's declared here as C,
	not C++, and with __declspec(dllexport), so defining it exports it, and
	no .def file is needed. A definition may repeat __declspec(dllexport) or
	leave it out, as this declaration comes first, which Visual C++ needs.
	MPQDraft finds it under its plain name, and also as compilers name a C
	function with WINAPI: "GetMPQDraftPlugin2@8" for MinGW and
	"_GetMPQDraftPlugin2@8" for Visual C++. Called by MPQDraft to obtain the
	plugin's functions, both in MPQDraft itself and in the game. It's called
	before any of the plugin's other functions.

	Returns TRUE on success, and FALSE on failure.

	Parameters:
		lpHost [in] - Tells the plugin about MPQDraft, and where the plugin
		has been loaded. Check its cbSize before using a member added later.
		lppMPQDraftPlugin [out] - Receives a pointer to the plugin's
		MPQDRAFTPLUGIN2. The structure must stay valid until the plugin is
		unloaded, so a single global one is best.
*/
#ifdef _WIN32
#define MPQDRAFT_EXPORT __declspec(dllexport)
#else
#define MPQDRAFT_EXPORT
#endif
MPQDRAFT_EXTERN_C MPQDRAFT_EXPORT BOOL WINAPI GetMPQDraftPlugin2(const MPQDRAFTHOST2 *lpHost, const MPQDRAFTPLUGIN2 **lppMPQDraftPlugin);

#endif // #ifndef QDPLUGIN_H