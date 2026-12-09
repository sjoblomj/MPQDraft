/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// coremessagetext.cpp : The messages of MPQDraft's core, in the user's language.
// See CoreMessage.h. Each text here is the same as the English one there, which
// a test checks.

#include "app/gui/helpers/coremessagetext.h"
#include <QCoreApplication>

namespace {
class CoreMessages
{
    Q_DECLARE_TR_FUNCTIONS(CoreMessages)
};
}

QString coreMessageTemplate(CoreMessageCode code)
{
    switch (code) {
    case CoreMessageCode::Text: return QStringLiteral("%1");
    case CoreMessageCode::InternalError: return CoreMessages::tr("Internal error: %1");
    case CoreMessageCode::Cancelled: return CoreMessages::tr("Operation cancelled by user");
    case CoreMessageCode::SEMPQOnlyOnWindows: return CoreMessages::tr("SEMPQ creation is only supported on Windows");
    case CoreMessageCode::PluginNotAdded: return CoreMessages::tr("The plugin hasn't been added.");
    case CoreMessageCode::PluginMessageNotUtf8: return CoreMessages::tr("(The plugin gave a message that isn't valid UTF-8 text.)");
    case CoreMessageCode::PluginNotLoaded: return CoreMessages::tr("The plugin '%1' could not be loaded.");
    case CoreMessageCode::PluginNotLoadedReason: return CoreMessages::tr("The file may not be a valid MPQDraft plugin, or it may be missing required dependencies.");
    case CoreMessageCode::FailedToLoadPlugin: return CoreMessages::tr("Failed to load plugin '%1'.");
    case CoreMessageCode::PluginFilesFailed: return CoreMessages::tr("The plugin couldn't give the files it needs in the game.");
    case CoreMessageCode::PluginFilesNotDistinct: return CoreMessages::tr("The plugin's files can't be told apart in the game.");
    case CoreMessageCode::PluginFileNumberedZero: return CoreMessages::tr("One of the plugin's files has the number 0, which is the plugin's own.");
    case CoreMessageCode::PluginFilesSameNumber: return CoreMessages::tr("Two of the plugin's files have the same number (%1).");
    case CoreMessageCode::SamePluginTwice: return CoreMessages::tr("The plugins '%1' and '%2' can't be used together, as they're the same plugin. Choose only one of them.");
    case CoreMessageCode::SamePluginNumber: return CoreMessages::tr("The plugins '%1' and '%2' can't be used together, as they have the same ID. They may be two copies of the same plugin.");
    case CoreMessageCode::TooManyPlugins: return CoreMessages::tr("Too many plugins selected. Maximum allowed: %1");
    case CoreMessageCode::TooManyPluginFiles: return CoreMessages::tr("Too many plugin modules. Plugins and their auxiliary modules exceed the limit. Maximum allowed: %1");
    case CoreMessageCode::PluginsConflict: return CoreMessages::tr("The plugins '%1' and '%2' can't be used together: '%1' doesn't work with the other. Choose only one of them.");
    case CoreMessageCode::PluginNeedsUnselected: return CoreMessages::tr("The plugin '%1' needs the plugin '%2', which isn't selected. Select that one too.");
    case CoreMessageCode::PluginNeedsMissing: return CoreMessages::tr("The plugin '%1' needs the plugin '%2', which isn't in the list. Add that one too.");
    case CoreMessageCode::PluginsInACircle: return CoreMessages::tr("The plugins %1 can't be used together: each has to be loaded after another of them.");
    case CoreMessageCode::SettingFilePathTooLong: return CoreMessages::tr("'%1': the file's path is too long.");
    case CoreMessageCode::TempFolderPathTooLong: return CoreMessages::tr("The folder for temporary files has too long a path.");
    case CoreMessageCode::NoTempFolder: return CoreMessages::tr("No folder for temporary files could be made.");
    case CoreMessageCode::SettingsNotWritten: return CoreMessages::tr("The plugin's settings couldn't be written to %1.");
    case CoreMessageCode::OptionWithoutEquals: return CoreMessages::tr("The plugin option '%1' has no '=', as in name=value.");
    case CoreMessageCode::OptionUnknownPlugin: return CoreMessages::tr("No selected plugin has the ID '%1', given in the plugin option '%2'.");
    case CoreMessageCode::OptionUnknownSetting: return CoreMessages::tr("No selected plugin has the setting '%1', given in the plugin option '%2'.");
    case CoreMessageCode::OptionAmbiguousSetting: return CoreMessages::tr("Several selected plugins have the setting '%1'. Give the plugin's ID with it, as one of %2.");
    case CoreMessageCode::SettingGivenTwice: return CoreMessages::tr("The setting '%1' is given more than once.");
    case CoreMessageCode::NoSuchSetting: return CoreMessages::tr("The plugin has no setting '%1'.");
    case CoreMessageCode::SettingNotYesOrNo: return CoreMessages::tr("'%1' must be yes or no, not '%2'.");
    case CoreMessageCode::SettingNotAChoice: return CoreMessages::tr("'%1' must be one of %2, not '%3'.");
    case CoreMessageCode::SettingNotOneLine: return CoreMessages::tr("'%1' must be on one line.");
    case CoreMessageCode::SettingOutputFolderMissing: return CoreMessages::tr("'%1': there's no folder %2 to write the file in.");
    case CoreMessageCode::SettingOutputFolderInSEMPQ: return CoreMessages::tr("'%1' is in a folder, %2, which players' computers may not have. A file name alone is in the game's folder.");
    case CoreMessageCode::SettingNotUtf8: return CoreMessages::tr("'%1' isn't valid UTF-8 text.");
    case CoreMessageCode::SettingNeedsValue: return CoreMessages::tr("'%1' needs a value.");
    case CoreMessageCode::SettingFileNotFullPath: return CoreMessages::tr("'%1': the file's path, %2, isn't a full path.");
    case CoreMessageCode::SettingFileMissing: return CoreMessages::tr("'%1': there's no file %2.");
    case CoreMessageCode::SettingFileNameUnusable: return CoreMessages::tr("'%1': the file %2 has a name that can't be used with this computer's language settings.");
    case CoreMessageCode::SettingFileWrongType: return CoreMessages::tr("'%1': the file must be a %2 file.");
    case CoreMessageCode::SEMPQOverItsMPQ: return CoreMessages::tr("The SEMPQ can't be saved over its MPQ: %1");
    case CoreMessageCode::SEMPQOverItsIcon: return CoreMessages::tr("The SEMPQ can't be saved over its icon: %1");
    case CoreMessageCode::SEMPQOverItsProgram: return CoreMessages::tr("The SEMPQ can't be saved over the program it starts: %1");
    case CoreMessageCode::SEMPQOverAPluginFile: return CoreMessages::tr("The SEMPQ can't be saved over a plugin file it contains: %1");
    case CoreMessageCode::OutputPathEmpty: return CoreMessages::tr("Output path is empty");
    case CoreMessageCode::SEMPQNameEmpty: return CoreMessages::tr("SEMPQ name is empty");
    case CoreMessageCode::PathTooLong: return CoreMessages::tr("Path is too long: %1");
    case CoreMessageCode::PluginFilesSameNumbers: return CoreMessages::tr("Two of the plugins' files have the same numbers (plugin %1, file %2), so the SEMPQ couldn't tell them apart: %3 and %4");
    case CoreMessageCode::MPQMissing: return CoreMessages::tr("The MPQ file does not exist: %1");
    case CoreMessageCode::OutputNotExe: return CoreMessages::tr("The SEMPQ's file name has to end in .exe, or Windows won't run it: %1");
    case CoreMessageCode::CantReplaceFile: return CoreMessages::tr("Unable to replace file, which may be in use or read-only: %1");
    case CoreMessageCode::CantCreateFile: return CoreMessages::tr("Unable to create file: %1");
    case CoreMessageCode::CantOpenFile: return CoreMessages::tr("Unable to open file: %1");
    case CoreMessageCode::CantWriteFile: return CoreMessages::tr("Unable to write to file: %1");
    case CoreMessageCode::CantExtractPatcher: return CoreMessages::tr("Unable to extract patcher DLL from resources");
    case CoreMessageCode::CantOpenEFS: return CoreMessages::tr("Unable to open EFS file for writing");
    case CoreMessageCode::CantWritePatcher: return CoreMessages::tr("Unable to write patcher DLL to EFS file");
    case CoreMessageCode::CantWritePlugins: return CoreMessages::tr("Unable to write plugins to file: %1");
    case CoreMessageCode::CantWritePluginList: return CoreMessages::tr("Unable to write the list of plugins to file: %1");
    case CoreMessageCode::CantOpenMPQ: return CoreMessages::tr("Unable to open MPQ: %1");
    case CoreMessageCode::MPQTooSmall: return CoreMessages::tr("Invalid MPQ file (too small): %1");
    case CoreMessageCode::MPQTooLarge: return CoreMessages::tr("The MPQ is too large for a SEMPQ, which can't be 4 GB or more: %1");
    case CoreMessageCode::OutOfMemory: return CoreMessages::tr("Unable to allocate memory (%1 bytes)");
    case CoreMessageCode::NoTarget: return CoreMessages::tr("Either registry parameters or target path must be specified");
    case CoreMessageCode::BothTargets: return CoreMessages::tr("Cannot specify both registry parameters and target path");
    case CoreMessageCode::RegistryFileNamesMissing: return CoreMessages::tr("Target filename and spawn filename are required for registry-based games");
    case CoreMessageCode::TargetWithoutFileName: return CoreMessages::tr("Invalid target path: cannot extract filename");
    case CoreMessageCode::IconMissing: return CoreMessages::tr("The icon file does not exist: %1");
    case CoreMessageCode::CantOpenIcon: return CoreMessages::tr("Unable to open icon file: %1");
    case CoreMessageCode::CantReadIcon: return CoreMessages::tr("Unable to read icon file: %1");
    case CoreMessageCode::InvalidIcon: return CoreMessages::tr("Invalid icon file: %1. %2.");
    case CoreMessageCode::CantReadResources: return CoreMessages::tr("Unable to read the resources of: %1");
    case CoreMessageCode::CantBeginResourceUpdate: return CoreMessages::tr("Unable to begin resource update on: %1");
    case CoreMessageCode::CantRemoveStubIcon: return CoreMessages::tr("Unable to remove the stub's own icon");
    case CoreMessageCode::CantUpdateIcon: return CoreMessages::tr("Unable to update icon resource #%1");
    case CoreMessageCode::CantUpdateGroupIcon: return CoreMessages::tr("Unable to update group icon resource");
    case CoreMessageCode::CantCommitResources: return CoreMessages::tr("Unable to commit resource updates to: %1");
    case CoreMessageCode::NoGameComponent: return CoreMessages::tr("No game component selected");
    case CoreMessageCode::RegistryKeyEmpty: return CoreMessages::tr("Custom registry key is empty");
    case CoreMessageCode::RegistryValueEmpty: return CoreMessages::tr("Custom registry value is empty");
    case CoreMessageCode::ExeFileNameEmpty: return CoreMessages::tr("Executable filename is empty");
    case CoreMessageCode::TargetFileNameEmpty: return CoreMessages::tr("Target filename is empty");
    case CoreMessageCode::CustomTargetEmpty: return CoreMessages::tr("Custom target path is empty");
    default:
        return QString();
    }
}

QString coreMessageText(const CoreMessage &message)
{
    // The values are put in once each, so a value with a % in it is kept as it is
    const QString text = coreMessageTemplate(message.code);
    QString result;
    for (int i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 1 < text.size() && text[i + 1] >= '1' && text[i + 1] <= '9') {
            const size_t index = (size_t)(text[i + 1].unicode() - '1');
            if (index < message.args.size()) {
                result += QString::fromStdString(message.args[index]);
            }
            ++i;
        } else {
            result += text[i];
        }
    }
    for (const CoreMessage &detail : message.details) {
        const QString detailText = coreMessageText(detail);
        if (!detailText.isEmpty()) {
            result += (result.isEmpty() ? QString() : QStringLiteral(" ")) + detailText;
        }
    }
    return result;
}
