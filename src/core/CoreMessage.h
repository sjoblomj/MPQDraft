/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// CoreMessage.h : A message for the user from the parts of MPQDraft that don't
// use Qt, such as the plugin manager and the SEMPQ creator. It's a code and the
// values that go in it, rather than a sentence, so that the GUI can put the
// sentence together in the user's language (coreMessageText in the GUI's
// helpers), while the command line shows it in English (CoreMessage::text).
//
// To add a message, add it to CORE_MESSAGES below, and to the GUI's
// coreMessageText, with the same English text. A test checks that the two
// agree.

#ifndef COREMESSAGE_H
#define COREMESSAGE_H

#include <string>
#include <vector>

// Each code, and its English text, with %1, %2 and on for the values
#define CORE_MESSAGES(X) \
	/* Text from elsewhere, such as a plugin's own, Windows', or a part of MPQDraft that only has English, shown as it is */ \
	X(Text, "%1") \
	X(InternalError, "Internal error: %1") \
	X(Cancelled, "Operation cancelled by user") \
	X(SEMPQOnlyOnWindows, "SEMPQ creation is only supported on Windows") \
	/* Plugins */ \
	X(PluginNotAdded, "The plugin hasn't been added.") \
	X(PluginMessageNotUtf8, "(The plugin gave a message that isn't valid UTF-8 text.)") \
	X(PluginNotLoaded, "The plugin '%1' could not be loaded.") \
	X(PluginNotLoadedReason, "The file may not be a valid MPQDraft plugin, or it may be missing required dependencies.") \
	X(FailedToLoadPlugin, "Failed to load plugin '%1'.") \
	X(PluginFilesFailed, "The plugin couldn't give the files it needs in the game.") \
	X(PluginFilesNotDistinct, "The plugin's files can't be told apart in the game.") \
	X(PluginFileNumberedZero, "One of the plugin's files has the number 0, which is the plugin's own.") \
	X(PluginFilesSameNumber, "Two of the plugin's files have the same number (%1).") \
	X(SamePluginTwice, "The plugins '%1' and '%2' can't be used together, as they're the same plugin. Choose only one of them.") \
	X(SamePluginNumber, "The plugins '%1' and '%2' can't be used together, as they have the same ID. They may be two copies of the same plugin.") \
	X(TooManyPlugins, "Too many plugins selected. Maximum allowed: %1") \
	X(TooManyPluginFiles, "Too many plugin modules. Plugins and their auxiliary modules exceed the limit. Maximum allowed: %1") \
	X(PluginsConflict, "The plugins '%1' and '%2' can't be used together: '%1' doesn't work with the other. Choose only one of them.") \
	X(PluginNeedsUnselected, "The plugin '%1' needs the plugin '%2', which isn't selected. Select that one too.") \
	X(PluginNeedsMissing, "The plugin '%1' needs the plugin '%2', which isn't in the list. Add that one too.") \
	X(PluginsInACircle, "The plugins %1 can't be used together: each has to be loaded after another of them.") \
	/* Plugin settings */ \
	X(SettingFilePathTooLong, "'%1': the file's path is too long.") \
	X(TempFolderPathTooLong, "The folder for temporary files has too long a path.") \
	X(NoTempFolder, "No folder for temporary files could be made.") \
	X(SettingsNotWritten, "The plugin's settings couldn't be written to %1.") \
	X(OptionWithoutEquals, "The plugin option '%1' has no '=', as in name=value.") \
	X(OptionUnknownPlugin, "No selected plugin has the ID '%1', given in the plugin option '%2'.") \
	X(OptionUnknownSetting, "No selected plugin has the setting '%1', given in the plugin option '%2'.") \
	X(OptionAmbiguousSetting, "Several selected plugins have the setting '%1'. Give the plugin's ID with it, as one of %2.") \
	X(SettingGivenTwice, "The setting '%1' is given more than once.") \
	X(NoSuchSetting, "The plugin has no setting '%1'.") \
	X(SettingNotYesOrNo, "'%1' must be yes or no, not '%2'.") \
	X(SettingNotAChoice, "'%1' must be one of %2, not '%3'.") \
	X(SettingNotOneLine, "'%1' must be on one line.") \
	X(SettingNotUtf8, "'%1' isn't valid UTF-8 text.") \
	X(SettingNeedsValue, "'%1' needs a value.") \
	X(SettingFileNotFullPath, "'%1': the file's path, %2, isn't a full path.") \
	X(SettingFileMissing, "'%1': there's no file %2.") \
	X(SettingFileNameUnusable, "'%1': the file %2 has a name that can't be used with this computer's language settings.") \
	X(SettingFileWrongType, "'%1': the file must be a %2 file.") \
	X(SettingOutputFolderMissing, "'%1': there's no folder %2 to write the file in.") \
	X(SettingOutputFolderInSEMPQ, "'%1' is in a folder, %2, which players' computers may not have. A file name alone is in the game's folder.") \
	/* SEMPQs */ \
	X(SEMPQOverItsMPQ, "The SEMPQ can't be saved over its MPQ: %1") \
	X(SEMPQOverItsIcon, "The SEMPQ can't be saved over its icon: %1") \
	X(SEMPQOverItsProgram, "The SEMPQ can't be saved over the program it starts: %1") \
	X(SEMPQOverAPluginFile, "The SEMPQ can't be saved over a plugin file it contains: %1") \
	X(OutputPathEmpty, "Output path is empty") \
	X(SEMPQNameEmpty, "SEMPQ name is empty") \
	X(PathTooLong, "Path is too long: %1") \
	X(PluginFilesSameNumbers, "Two of the plugins' files have the same numbers (plugin %1, file %2), so the SEMPQ couldn't tell them apart: %3 and %4") \
	X(MPQMissing, "The MPQ file does not exist: %1") \
	X(OutputNotExe, "The SEMPQ's file name has to end in .exe, or Windows won't run it: %1") \
	X(CantReplaceFile, "Unable to replace file, which may be in use or read-only: %1") \
	X(CantCreateFile, "Unable to create file: %1") \
	X(CantOpenFile, "Unable to open file: %1") \
	X(CantWriteFile, "Unable to write to file: %1") \
	X(CantExtractPatcher, "Unable to extract patcher DLL from resources") \
	X(CantOpenEFS, "Unable to open EFS file for writing") \
	X(CantWritePatcher, "Unable to write patcher DLL to EFS file") \
	X(CantWritePlugins, "Unable to write plugins to file: %1") \
	X(CantWritePluginList, "Unable to write the list of plugins to file: %1") \
	X(CantOpenMPQ, "Unable to open MPQ: %1") \
	X(MPQTooSmall, "Invalid MPQ file (too small): %1") \
	X(MPQTooLarge, "The MPQ is too large for a SEMPQ, which can't be 4 GB or more: %1") \
	X(OutOfMemory, "Unable to allocate memory (%1 bytes)") \
	X(NoTarget, "Either registry parameters or target path must be specified") \
	X(BothTargets, "Cannot specify both registry parameters and target path") \
	X(RegistryFileNamesMissing, "Target filename and spawn filename are required for registry-based games") \
	X(TargetWithoutFileName, "Invalid target path: cannot extract filename") \
	X(IconMissing, "The icon file does not exist: %1") \
	X(CantOpenIcon, "Unable to open icon file: %1") \
	X(CantReadIcon, "Unable to read icon file: %1") \
	X(InvalidIcon, "Invalid icon file: %1. %2.") \
	X(CantReadResources, "Unable to read the resources of: %1") \
	X(CantBeginResourceUpdate, "Unable to begin resource update on: %1") \
	X(CantRemoveStubIcon, "Unable to remove the stub's own icon") \
	X(CantUpdateIcon, "Unable to update icon resource #%1") \
	X(CantUpdateGroupIcon, "Unable to update group icon resource") \
	X(CantCommitResources, "Unable to commit resource updates to: %1") \
	/* The SEMPQ wizard's choices */ \
	X(NoGameComponent, "No game component selected") \
	X(RegistryKeyEmpty, "Custom registry key is empty") \
	X(RegistryValueEmpty, "Custom registry value is empty") \
	X(ExeFileNameEmpty, "Executable filename is empty") \
	X(TargetFileNameEmpty, "Target filename is empty") \
	X(CustomTargetEmpty, "Custom target path is empty")

enum class CoreMessageCode
{
	None,
#define CORE_MESSAGE_CODE(name, english) name,
	CORE_MESSAGES(CORE_MESSAGE_CODE)
#undef CORE_MESSAGE_CODE
	Count
};

struct CoreMessage
{
	CoreMessageCode code = CoreMessageCode::None;
	// The values for %1, %2 and on, in UTF-8
	std::vector<std::string> args;
	// What follows the message, each after a space, such as the reason for it
	std::vector<CoreMessage> details;

	CoreMessage() {}
	CoreMessage(CoreMessageCode messageCode, const std::vector<std::string> &messageArgs = std::vector<std::string>(),
		const std::vector<CoreMessage> &messageDetails = std::vector<CoreMessage>())
		: code(messageCode), args(messageArgs), details(messageDetails) {}

	// Text that's shown as it is, in UTF-8
	static CoreMessage plain(const std::string &text) { return CoreMessage(CoreMessageCode::Text, {text}); }

	bool empty() const { return code == CoreMessageCode::None; }
	void clear() { *this = CoreMessage(); }

	// The message in English, in UTF-8
	std::string text() const;
};

// The English text of a code, with %1, %2 and on for the values
const char *coreMessageEnglish(CoreMessageCode code);

// Puts the values in for %1 to %9, once each place, so a value with a % in it is kept as it is
std::string fillCoreMessage(const std::string &text, const std::vector<std::string> &args);

#endif
