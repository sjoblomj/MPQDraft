/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// PluginManager.h : The plugins MPQDraft knows of, and what can be used together

#ifndef PLUGINMANAGER_H
#define PLUGINMANAGER_H

#include "core/CoreMessage.h"
#include "core/System.h"

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <cstdint>
#include "core/PatcherApi.h"
#include "core/PatchTarget.h"
#include "core/PluginDescription.h"

class CPlugin;

// What PluginManager knows of a plugin that's been added. PluginManager owns
// it, and with it the plugin and its DLL, which are freed with it.

struct PluginInfo
{
    std::string strFileName;

    // The plugin's component number, which its modules are given. Old-style
    // plugins choose it with Identify, and new-style plugins get it from
    // PluginManager.
    uint32_t dwPluginID;

    // The plugin's name, in UTF-8 whichever style the plugin is
    std::string strPluginName;
    // What a new-style plugin says about itself. Empty for old-style plugins.
    PluginDescription description;

    // Null until it's loaded, which for a new-style plugin is once it's needed
    LibraryHandle hDLLModule;

    // Null until it's loaded, and always on other systems than Windows
    CPlugin *pPlugin;

    // Whether loading the plugin's code failed, once it was needed, and why
    bool bLoadFailed;
    CoreMessage loadError;

    // The program a new-style plugin's CanPatchExecutable last refused, or
    // empty, and why, for when it's unloaded again. See checkCompatibility.
    std::string refusedProgram;
    CoreMessage refusal;

    PluginInfo()
            : dwPluginID(0)
            , hDLLModule(nullptr)
            , pPlugin(nullptr)
            , bLoadFailed(false)
    {
    }
    ~PluginInfo();

    // The ID the user knows the plugin by: a new-style plugin's, from its
    // description, or an old-style plugin's number, in hexadecimal
    std::string idText() const;

    PluginInfo(const PluginInfo&) = delete;
    PluginInfo& operator=(const PluginInfo&) = delete;
};

/*	PluginManager
	It does three jobs, each in a file of its own:
	- PluginManager.cpp: the list of known plugins, loading and unloading
	  their DLLs, and their modules
	- PluginSelection.cpp: the rules of what can be used together: the games
	  they're for, MPQDraft's limits, and whether they're ready
	- PluginManagerSettings.cpp: new-style plugins' settings: given, resolved
	  against what they declare, and written as modules

	prepare does the whole selection at once, in the order it has to be done,
	which is what the command line and the GUI use to start a game or make a
	SEMPQ. The single steps are for showing the selection's state as it
	changes.

	The functions that may load a plugin's DLL, which runs its code, aren't
	const: validateSelection, checkCompatibility, checkReadiness,
	getPluginModules and prepare.

	Plugins are known by their full path, in the system code page.
*/

class PluginManager {
public:
    PluginManager() = default;
    ~PluginManager() { clear(); }

    /*	addPlugin
            Returns false, with why in errorMessage, if it isn't a usable plugin.
            One that's been added already gives what it gave then.

            A new-style plugin is added from its description, on any system, and
            its DLL is only loaded once one of its functions is needed. If that
            fails, the function that needed it says why. An old-style plugin has
            to be loaded to be listed, so it's loaded now, and refused on other
            systems than Windows. */
    bool addPlugin(const std::string &path, CoreMessage &errorMessage);


    /*	removePlugin
            Deletes the plugin and frees its DLL. One that was refused is
            forgotten, so it's tried again if it's added. Returns false if it
            wasn't known. */
    bool removePlugin(const std::string &path);

    void clear();

    /*	unloadNewStylePlugins
            Frees the new-style plugins' DLLs, which are loaded again once
            they're needed. The plugins stay added. The GUI does so once it has
            asked them, as it may stay open for long: Wine, unlike Windows, lets
            the file of a loaded DLL be written over, such as by its author's
            build, and MPQDraft crashes if it is. Old-style plugins have to stay
            loaded, as MPQDraftPlugin.h says. */
    void unloadNewStylePlugins();

    // Forgets which programs the plugins refused, for when the game or the
    // plugins may have changed
    void forgetRefusals();

    // Null if it isn't known. PluginManager owns it.
    const PluginInfo* getPluginInfo(const std::string &path) const;

    // Whether the plugin was added, rather than refused
    bool isPluginLoaded(const std::string &path) const;

    struct ValidationResult {
        bool valid;
        int selectedCount;
        int totalModules;            // The plugins' modules besides their DLLs
        CoreMessage errorMessage;
    };

    /*	validateSelection
            Whether the plugins can be used together: they're within
            MAX_MPQDRAFT_PLUGINS and MAX_AUXILIARY_MODULES, and no two have the same
            component number, as they would get each other's modules in the game,
            or, as two versions of a plugin do, the same ID.

            Counting their modules loads new-style plugins, unless loadPlugins is
            false, when only the modules of those that are loaded already are
            counted. On other systems than Windows, none are. */
    ValidationResult validateSelection(const std::vector<std::string> &selectedPaths, bool loadPlugins = true);

    /*	configurePlugin
            Shows an old-style plugin's own dialog, over the window hwnd (an HWND).
            Returns false if it fails, and always on other systems than Windows. */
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
    bool checkReadiness(const ReadinessInput &input, std::vector<ReadinessMessage> &messages);

    /*	Compatibility
        Whether a plugin can be used with a game, from checkCompatibility. */
    struct Compatibility {
        bool compatible = true;
        // The games the plugin is for instead, as shown to the user, if that's why
        std::vector<std::string> otherGames;
        // Whether the plugin's CanPatchExecutable refused the program
        bool refusesProgram = false;
        // Why, as the plugin said, or empty if it didn't
        CoreMessage refusal;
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
        that checking doesn't run new-style plugins that aren't used. One that
        isn't asked, but refused the same program before, is still refused. */
    Compatibility checkCompatibility(const std::string &path, const std::vector<std::string> &games,
                                     const std::string &program, bool loadIfNeeded);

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
        defaults of the rest, as MPQDRAFTSETTING2 describes. A setting that
        isn't enabled (see IsSettingEnabled) isn't checked, and gets its
        default, or no file, whatever was given. Adds an error to
        messages for each problem: a value that isn't valid, a required
        setting without one, or a setting the plugin doesn't have. Returns
        true if there were none. Old-style plugins have no settings. */
    bool resolveSettings(const std::string &path, const SettingValues &given,
                         std::vector<std::pair<std::string, std::string>> &values,
                         std::vector<ReadinessMessage> &messages) const;

    /*	prepare
            Everything between "these plugins are chosen" and "these are the
            modules to start the game or make the SEMPQ with", in the order it has
            to be done: checkCompatibility (only the games for a SEMPQ),
            validateSelection, checkReadiness, and each plugin's modules and those
            of its settings, which are written to tempDir, in the system code page.
            input's plugins are ignored. If it returns false, prepared says why: in
            incompatible, the plugins that can't be used with the game, in
            messages, the errors the plugins gave, or in error, anything else, with
            the plugin's name in errorPlugin if it was one plugin's. */
    struct Preparation {
        std::vector<std::string> plugins;            // Those given that have been added, in the order they're loaded in
        std::vector<MPQDRAFTPLUGINMODULE> modules;   // Each plugin's, and those of its settings, in that order
        std::vector<ReadinessMessage> messages;      // What the plugins said when asked whether they're ready
        std::vector<std::pair<std::string, Compatibility>> incompatible;  // By plugin path
        CoreMessage error;
        std::string errorPlugin;                     // UTF-8, or empty
    };
    bool prepare(const std::vector<std::string> &selection, ReadinessInput input, const std::string &tempDir,
                 Preparation &prepared);

    /*	getPluginModules
        Appends a plugin's modules, and returns true: the plugin's DLL itself,
        as module 0, which is run, then those its GetModules gives. If the plugin
        can't be loaded, or its GetModules fails or gives modules that can't
        be used, appends nothing and returns false, with why in error, in
        English, including the plugin's own message if it gives one. The
        plugin would be missing its files in the game, so the patch should
        stop. */
    bool getPluginModules(const std::string &path, std::vector<MPQDRAFTPLUGINMODULE> &modules, CoreMessage &error);

private:
    // The plugins added, by path
    std::map<std::string, std::unique_ptr<PluginInfo>> loadedPlugins;

    // The plugins refused, by path, with why
    std::map<std::string, CoreMessage> failedPlugins;

    // The component number the next new-style plugin gets. Unlikely to match
    // an old-style plugin's ID, and validateSelection refuses it if it does.
    uint32_t nextComponentNumber = 0x51440001;  // "QD", then a count

    // Loads an old-style plugin's DLL, or reads a new-style plugin's description.
    // error receives why it failed, or is left empty if there's nothing to add.
    static bool LoadPluginInfo(const char* fileName, PluginInfo &pluginInfo, CoreMessage &error);

    PluginManager(const PluginManager&) = delete;
    PluginManager& operator=(const PluginManager&) = delete;
};

#endif // PLUGINMANAGER_H
