/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginManager.h : Plugin management business logic
// Handles plugin loading, validation, and lifecycle management

#ifndef PLUGINMANAGER_H
#define PLUGINMANAGER_H

#include "core/CoreMessage.h"
#include "core/System.h"

#include <string>
#include <vector>
#include <map>
#include <set>
#include <cstdint>
#include "core/PatcherApi.h"
#include "core/PatchTarget.h"
#include "core/PluginDescription.h"

class CPlugin;  // See PluginLoader.h

/////////////////////////////////////////////////////////////////////////////
/*	PluginInfo
	A simple structure to hold information about a loaded plugin.
	This is a lightweight, non-GUI alternative to CPluginPage::PLUGINENTRY
	that can be used by both CLI and GUI code. */

struct PluginInfo
{
    // The path of the plugin
    std::string strFileName;

    // The plugin's component number, which its modules are given. Old-style
    // plugins choose it with Identify, and new-style plugins get it from
    // PluginManager.
    uint32_t dwPluginID;

    // The plugin's name, in UTF-8 whichever style the plugin is
    std::string strPluginName;
    // What a new-style plugin says about itself. Empty for old-style plugins.
    PluginDescription description;

    // The plugin's DLL handle (caller is responsible for freeing). A new-style
    // plugin's DLL is only loaded once it's needed, so this is null until then.
    LibraryHandle hDLLModule;

    // The plugin, of either style (caller is responsible for cleanup). Null
    // until the plugin is loaded, and always on other systems than Windows,
    // which can't load it.
    CPlugin *pPlugin;

    // Whether loading the plugin's code failed, once it was needed, and why
    bool bLoadFailed;
    CoreMessage loadError;

    PluginInfo()
            : dwPluginID(0)
            , hDLLModule(nullptr)
            , pPlugin(nullptr)
            , bLoadFailed(false)
    {
    }
};

/////////////////////////////////////////////////////////////////////////////
/*	PluginManager
	Manages plugin loading, validation, and lifecycle.

	This class is completely frontend-free and uses only STL containers.
	It can be used by both GUI and CLI code.

	It does three jobs, each in a file of its own:
	- PluginManager.cpp: the list of known plugins, loading and unloading
	  their DLLs, and their modules
	- PluginSelection.cpp: the rules of what can be used together: the order
	  plugins load in, what they need and conflict with, the games they're
	  for, MPQDraft's limits, and whether they're ready
	- PluginManagerSettings.cpp: new-style plugins' settings: given, resolved
	  against what they declare, and written as modules

	prepare does the whole selection at once, in the order it has to be done,
	which is what the command line and the plugin page use to start a game or
	make a SEMPQ. The single steps are for showing the selection's state as
	it changes. The language plugins are told is PluginLoader's, which owns
	the host they get.
*/

class PluginManager {
public:
    PluginManager() = default;
    ~PluginManager() { clear(); }

    /////////////////////////////////////////////////////////////////////////////
    // Plugin Loading/Unloading

    /*	addPlugin
        Attempts to load a plugin from the specified path.

        Parameters:
            path [in] - Full path to the plugin DLL file
            errorMessage [out] - Populated with error description on failure

        Returns:
            true on success, false on failure

        Notes:
            - If the plugin is already loaded or failed, returns true (no-op)
            - On Windows, reads a new-style plugin's description, and only
              loads its DLL once one of its functions is needed: when it's
              selected (validateSelection), asked whether it's ready, or for its
              modules. A plugin that fails then says why in those. An old-style
              plugin's DLL is loaded and validated now.
            - On other platforms, it fails, as plugins are Windows DLLs
            - Failed plugins are tracked in failedPlugins set */
    bool addPlugin(const std::string &path, CoreMessage &errorMessage);


    /*	removePlugin
        Unloads a plugin and removes it from tracking.

        Parameters:
            path [in] - Full path to the plugin to remove

        Returns:
            true if plugin was found and removed, false otherwise

        Notes:
            - Calls FreeLibrary on the DLL handle
            - Deletes the PluginInfo structure
            - Removes from both loadedPlugins and failedPlugins */
    bool removePlugin(const std::string &path);

    /*	clear
        Unloads all plugins and clears all tracking data.

        Notes:
            - Called automatically by destructor
            - Frees all DLL handles
            - Deletes all PluginInfo structures */
    void clear();

    /////////////////////////////////////////////////////////////////////////////
    // Plugin Information

    /*	getLoadedPlugins
        Returns a list of paths for all successfully loaded plugins.

        Returns:
            Vector of plugin file paths */
    std::vector<std::string> getLoadedPlugins() const;

    /*	getFailedPlugins
        Returns a list of paths for all plugins that failed to load.

        Returns:
            Vector of plugin file paths */
    std::vector<std::string> getFailedPlugins() const;

    /*	getPluginInfo
        Retrieves the PluginInfo structure for a loaded plugin.

        Parameters:
            path [in] - Full path to the plugin

        Returns:
            Pointer to PluginInfo, or nullptr if not found

        Notes:
            - The returned pointer is owned by PluginManager
            - Do not delete the returned pointer */
    const PluginInfo* getPluginInfo(const std::string &path) const;

    /*	isPluginLoaded
        Checks if a plugin is successfully loaded.

        Parameters:
            path [in] - Full path to the plugin

        Returns:
            true if plugin is loaded, false otherwise */
    bool isPluginLoaded(const std::string &path) const;

    /*	isPluginFailed
        Checks if a plugin failed to load.

        Parameters:
            path [in] - Full path to the plugin

        Returns:
            true if plugin failed to load, false otherwise */
    bool isPluginFailed(const std::string &path) const;

    /////////////////////////////////////////////////////////////////////////////
    // Validation

    /*	ValidationResult
        Structure containing the results of plugin selection validation. */
    struct ValidationResult {
        bool valid;                  // true if selection is valid
        int selectedCount;           // Number of selected plugins
        int totalModules;            // The plugins' modules besides their DLLs
        CoreMessage errorMessage;    // Error description if !valid
    };

    /*	validateSelection
        Validates a selection of plugins against MPQDraft limits.

        Parameters:
            selectedPaths [in] - Paths of plugins to validate

        Returns:
            ValidationResult structure with validation details

        Notes:
            - Checks against MAX_MPQDRAFT_PLUGINS limit
            - Checks against MAX_AUXILIARY_MODULES limit
            - Checks that no two plugins have the same component number, as
              they would get each other's modules in the game
            - Checks that no two new-style plugins have the same ID, such as
              two versions of the same plugin
            - Checks that every plugin has the plugins it needs, and none it
              conflicts with, as orderSelection does
            - On Windows, calls GetModules() to count auxiliary modules, which
              loads new-style plugins, unless loadPlugins is false, when only
              the modules of plugins that are loaded already are counted
            - On other platforms, we can only count plugins (not auxiliary modules) */
    ValidationResult validateSelection(const std::vector<std::string> &selectedPaths, bool loadPlugins = true) const;

    /*	orderSelection
        Puts the selected plugins in the order they're to be loaded in, which
        is the order given, except that a new-style plugin comes after those
        its description says it's loaded after or needs. See OrderPlugins.
        Returns false, with why in error, in English, if they can't be used
        together as selected; ordered is then the order given. Doesn't load
        any plugin. Paths of plugins that haven't been added are left out. */
    bool orderSelection(const std::vector<std::string> &selectedPaths, std::vector<std::string> &ordered, CoreMessage &error) const;

    /////////////////////////////////////////////////////////////////////////////
    // Plugin Operations (Windows-only)

    /*	configurePlugin
        Calls the plugin's Configure() method to show its configuration dialog.

        Parameters:
            path [in] - Full path to the plugin
            hwnd [in] - Parent window handle (HWND cast to void*)

        Returns:
            true on success, false on failure

        Notes:
            - Only works on Windows
            - Returns false on non-Windows systems
            - Plugin must be successfully loaded */
    bool configurePlugin(const std::string &path, void *hwnd);

    // The values of a plugin's settings, by name, in UTF-8. File settings are
    // full paths.
    typedef std::map<std::string, std::string> SettingValues;

    /*	ReadinessInput
        What's about to be patched, for checkReadiness. Paths are in the
        system code page. */
    struct ReadinessInput {
        bool forSEMPQ = false;            // Making a SEMPQ, rather than starting the game
        bool noUI = false;                // From the command line
        std::string game;                 // As the command line names it, or empty
        // When game is empty as the program is more than one game's, such as War3.exe, the games it may be
        std::vector<std::string> possibleGames;
        std::string targetPath;           // The game's program, or empty
        std::vector<std::string> mpqs;    // Lowest priority first
        std::vector<std::string> plugins; // The selected plugins, in load order
        std::map<std::string, SettingValues> settings;  // By plugin path. Settings not given get their defaults.

        // Sets targetPath, and game and possibleGames from its file name
        void setProgram(const std::string &program);
        // Sets them from what's about to be patched, or made a SEMPQ for: the
        // program the MPQs and plugins are for, as the launcher or stub finds
        // it here. A launcher without its game beside it is patched itself. A
        // supported game's registry entry is that game, as it's installed
        // here, if it is. Another registry entry is known by its file names.
        void setTarget(const PatchTarget &target);
        // The games the program may be, for checkCompatibility: game alone, if it's known
        std::vector<std::string> gamesItMayBe() const;
    };

    /*	ReadinessMessage
        A problem a plugin reported, or one MPQDraft found with it. */
    struct ReadinessMessage {
        std::string pluginName;  // UTF-8
        bool error;              // Otherwise a warning
        CoreMessage text;
    };

    /*	checkReadiness
        Asks each selected plugin whether it's ready to be used with what's
        selected, loading it first if needed. Returns true if none reported an
        error. messages receives every error and warning, in plugin order.
        An old-style plugin that isn't ready gets a general error, and a
        plugin that can't be loaded an error saying why. */
    bool checkReadiness(const ReadinessInput &input, std::vector<ReadinessMessage> &messages) const;

    /*	Compatibility
        Whether a plugin can be used with a game, from checkCompatibility. */
    struct Compatibility {
        bool compatible = true;
        // The games the plugin is for instead, as shown to the user, if that's why
        std::vector<std::string> otherGames;
        // Whether the plugin's CanPatchExecutable refused the program
        bool refusesProgram = false;
    };

    /*	checkCompatibility
        Whether a plugin can be used with a game, and its program, in the
        system code page. games are the games it may be, named as the command
        line names them, as ReadinessInput::gamesItMayBe gives them: one, or
        several when they share a program. A plugin whose description lists
        games is only for those, and can be used if it's for any of the games
        given, or if none is, as the game isn't one MPQDraft knows. If
        program isn't empty, the plugin's CanPatchExecutable is also asked,
        but only if the plugin is loaded already, or loadIfNeeded is set, so
        that checking doesn't run new-style plugins that aren't used. */
    Compatibility checkCompatibility(const std::string &path, const std::vector<std::string> &games,
                                     const std::string &program, bool loadIfNeeded) const;

    /*	getSettingModules
        The modules that carry a new-style plugin's settings into the game,
        as PluginSettings.h describes: one with the values, written to a new
        file in tempDir, and one for each file setting that has a file. The
        caller deletes tempDir once the game has ended, or the SEMPQ has been
        made. Appends to modules and returns true, or returns false with the
        reasons in error, in English, if the settings aren't valid or the file
        can't be written. Old-style plugins have none. tempDir is in the
        system code page. */
    bool getSettingModules(const std::string &path, const SettingValues &given, const std::string &tempDir,
                           std::vector<MPQDRAFTPLUGINMODULE> &modules, CoreMessage &error) const;

    /*	assignSettingOptions
        Assigns settings given as text, as on the command line, to the
        selected plugins. Each option is "name=value", for the one selected
        plugin that has a setting by that name, or "id:name=value", for the
        plugin with that ID. A file setting's value is made a full path,
        relative to the current folder. Options are UTF-8. Adds to settings,
        by plugin path, and returns true, or returns false with why in error,
        in English. The values themselves are checked by resolveSettings. */
    bool assignSettingOptions(const std::vector<std::string> &plugins, const std::vector<std::string> &options,
                              std::map<std::string, SettingValues> &settings, CoreMessage &error) const;

    /*	resolveSettings
        The values a plugin's settings will have, in the order the plugin
        declares them: those given, with yes and no as "1" and "0", and the
        defaults of the rest, as MPQDRAFTSETTING2 describes. Adds an error to
        messages for each problem: a value that isn't valid, a required
        setting without one, or a setting the plugin doesn't have. Returns
        true if there were none. Old-style plugins have no settings. */
    bool resolveSettings(const std::string &path, const SettingValues &given,
                         std::vector<std::pair<std::string, std::string>> &values,
                         std::vector<ReadinessMessage> &messages) const;

    /*	prepare
        Everything between "these plugins are chosen" and "these are the
        modules to start the game or make the SEMPQ with", in the order it has
        to be done: orders the selection as orderSelection does, checks that
        each plugin can be used with the game and its program as
        checkCompatibility does (only the games for a SEMPQ), checks the
        selection as validateSelection does, asks the plugins whether they're
        ready as checkReadiness does, with input's settings, and gets each
        plugin's modules and those of its settings, which are written to
        tempDir, in the system code page. input's plugins are ignored. Returns
        true if the plugins can be used: prepared then has them in order, with
        their modules, and the warnings they gave. Otherwise it returns false,
        and prepared says why: in incompatible, the plugins that can't be used
        with the game, in messages, the errors the plugins gave, or in error,
        anything else, with the plugin's name in errorPlugin if it was one
        plugin's. The single steps stay, for showing the state of the
        selection as it changes. */
    struct Preparation {
        std::vector<std::string> ordered;            // The plugins, in the order they're loaded in
        std::vector<MPQDRAFTPLUGINMODULE> modules;   // Each plugin's, and those of its settings, in that order
        std::vector<ReadinessMessage> messages;      // What the plugins said when asked whether they're ready
        std::vector<std::pair<std::string, Compatibility>> incompatible;  // By plugin path
        CoreMessage error;
        std::string errorPlugin;                     // UTF-8, or empty
    };
    bool prepare(const std::vector<std::string> &selection, ReadinessInput input, const std::string &tempDir,
                 Preparation &prepared) const;

    /*	getPluginModuleCount
        Gets the number of auxiliary modules for a plugin.

        Parameters:
            path [in] - Full path to the plugin

        Returns:
            Number of auxiliary modules, or 0 if plugin not found

        Notes:
            - Only works on Windows
            - Returns 0 on other platforms
            - Calls plugin's GetModules() method */
    int getPluginModuleCount(const std::string &path) const;

    /*	getPluginModules
        Gets all modules for a plugin (the plugin DLL itself + any auxiliary modules).

        Parameters:
            path [in] - Full path to the plugin

        Returns:
            Vector of MPQDRAFTPLUGINMODULE structures. The first entry is always
            the plugin DLL itself (with dwModuleID=0, bExecute=TRUE). Any subsequent
            entries are auxiliary data files returned by the plugin's GetModules().

        Notes:
            - Returns empty vector if plugin not found or not loaded
            - On Windows, calls plugin's GetModules() to get auxiliary modules
            - On other platforms, only returns the plugin DLL entry */
    std::vector<MPQDRAFTPLUGINMODULE> getPluginModules(const std::string &path) const;

    /*	getPluginModules
        Appends a plugin's modules, as above, and returns true. If the plugin
        can't be loaded, or its GetModules fails or gives modules that can't
        be used, appends nothing and returns false, with why in error, in
        English, including the plugin's own message if it gives one. The
        plugin would be missing its files in the game, so the patch should
        stop. */
    bool getPluginModules(const std::string &path, std::vector<MPQDRAFTPLUGINMODULE> &modules, CoreMessage &error) const;

private:
    // Map of plugin paths to their loaded info
    std::map<std::string, PluginInfo*> loadedPlugins;

    // Set of plugin paths that failed to load
    std::set<std::string> failedPlugins;

    // The component number the next new-style plugin gets. Unlikely to match
    // an old-style plugin's ID, and validateSelection refuses it if it does.
    uint32_t nextComponentNumber = 0x51440001;  // "QD", then a count

    // Helper function to load a plugin DLL and retrieve its information. error
    // receives why it failed, or is left empty if there's nothing to add.
    static bool LoadPluginInfo(const char* fileName, PluginInfo &pluginInfo, std::string &error);

    // Non-copyable
    PluginManager(const PluginManager&) = delete;
    PluginManager& operator=(const PluginManager&) = delete;
};

#endif // PLUGINMANAGER_H
