# Changelog

All notable changes to this project from 2009 and onwards will be documented in this file. Listed are a number of old releases (between 2002-01-01 and 2008-08-21) - but that list is not comprehensive. It is unknown what was changed in those releases.

## Unreleased

### Added
- MPQs, plugins (.qdp) and folders of MPQs dropped on MPQDraft, or opened with it, are added to the patch wizard, which opens straight away.
- Automated tests, which run with every build on GitHub. These include running a stand-in game through the patcher.

### Changed
- MPQDraft now starts games in a way that antivirus software is less likely to flag as suspicious.
- MPQDraft's files, and the SEMPQs it creates, are now much smaller and say what they are, which also makes antivirus software less likely to flag them.
- Standard buttons and dialogs, such as the wizards' Next and Cancel buttons, are now translated in every release.
- The patch wizard is now wider and less tall, so its welcome text fits without scrolling.
- Releases are no longer packed with Enigma Virtual Box, which made many antivirus programs flag MPQDraft.

### Fixed
- Pictures and icons are no longer tiny next to the text on high-resolution screens.
- MPQs higher up in the patch wizard's list now take priority over those below them, as the wizard says. Saved lists may need reordering.
- Games, mods and plugins in folders with non-English letters now work. If a name can't be used with the system's language settings, MPQDraft now says so.
- Games picked with a Browse button now start in the right folder, and SEMPQs made this way now find their game.
- Relative paths on the command line now work from any folder.
- Using more than 8 MPQs or plugins on the command line now gives a clear error, instead of crashing the game.
- Very long paths and game parameters no longer cause crashes. Paths that are too long now give a clear error.
- A plugin that reports the wrong number of files can no longer crash MPQDraft.
- Damaged icon files are now rejected with a clear error when creating a SEMPQ.
- Fixed crashes in games that look up certain system or Storm functions while patched.
- Diablo, Hellfire and Lords of Magic SE are patched again when started from the patch wizard, as in 2009. The wizard waited for the game to restart itself, so nothing was patched if it didn't.
- Extended redirection is off again for games picked with a Browse button, as in 2009, and the SEMPQ wizard no longer turns it back on when switching tabs. Supported games still use their own setting.
- The patch wizard no longer lets you remember a game without picking its executable, which left the game unusable in the list.
- The SEMPQ wizard's Custom Registry tab now fills in the selected game's shunt count, as it does its extended redirection setting.
- A shunt count given on the command line when creating a SEMPQ for a supported game is now used, instead of being quietly replaced by the game's own.
- Diablo II Mod Manager files (.d2m), which are MPQs, can be picked in the wizards and added from a folder again, as in 2009. They can also be dropped on MPQDraft.
- SEMPQs with words like "Patch", "Update" or "Setup" in their name no longer ask for administrator rights, or start the game as administrator. The same goes for MPQDraft itself.
- Dropping a file on MPQDraft, or starting it from a shortcut with extra arguments, opens the window again, instead of quietly doing nothing.
- A game with unusual or protected program files no longer crashes while MPQDraft patches it, as in 2009.
- The SEMPQ name box now stops at the length a SEMPQ can hold, which is fewer letters in Chinese, Japanese or Korean. Longer names used to be cut off without warning, sometimes in the middle of a letter.
- Adding an MPQ or plugin that's already in the list ticks it, as in 2009, instead of doing nothing.
- A folder added to the patch wizard's MPQ list stays in the list again, with its MPQs listed under it, as in 2009. MPQs added to the folder or removed from it show up the next time. An MPQ can be moved out of its folder to change where it's loaded, and stays in the folder as well.



## 2026-09-13

### Added
- Chinese (Simplified) translation -- thanks to @jzy-chitong56.
- Language menu, so the UI language can be switched at runtime instead of only following the OS locale.
- Documentation and tooling for building MPQDraft on Arch Linux.

### Changed
- Translations are now embedded directly into the executable as a Qt resource, instead of being shipped as loose `.qm` files - simplifying both the build and the release artifacts.
- Qt's own built-in translations (e.g. standard dialog buttons) are now bundled and loaded automatically, so dialogs are no longer stuck in English when another language is selected.
- The main window's buttons are now translated as well.
- Made the Windows CI build pipeline more reliable: Enigma Virtual Box is now fetched via winget with a retry/fallback, and a couple of build script bugs were fixed.

### Fixed
- Translations not taking effect due to the translator object being destroyed right after being installed.



## 2026-02-04

### Added
- Swedish translation (AI translated; lightly humanly verified).
- Korean translation (AI translated; not humanly verified).

### Changed
- SEMPQs no longer requires that the user provides an MPQ file. Now an MPQ file OR plugins are required.



## 2026-01-01

### Added
- Completely rewritten GUI in Qt. It has a few more features than the old and is more structured.
- More help for the user, with texts that explain what things do.
- Ability to patch games without built-in support.
- CLI that can do all that the GUI can (except configure plugins, which for technical reasons is not feasible from the terminal in a pretty way - if you want to configure a plugin, use the GUI once and then the plugins in the CLI should have the same settings)
- Support for adding custom icons to SEMPQs.
- Cross-compilation is now possible. Using MinGW-w64, one can now compile the code from a Linux machine (Mac too presumably). MPQDraft itself is still very much a Windows 32-bit only program though, but at least you no longer need a Windows machine to build it.

### Changed
- Supported games always start with their own default parameters and extended redirection setting. To change them, use the patch wizard's Custom Executable tab, where they can be remembered under the game's name, or the SEMPQ wizard's Custom Registry tab.

### Removed
- MFC dependency from the 1990s. The GUI is now based on Qt, and the application is now cross-compilable



## 2025-11-18

### Added
- GitHub Actions build pipeline to compile for Windows.
- The CLI will now check that plugins are properly configured.
- Added `--help` and `--version` arguments to the CLI.
- The pipeline will now build separate executables, one CLI (MFC free) and one GUI (MFC dependent, also including CLI).

### Changed
- Refactored codebase.
- Changed CLI commands to be more Unix-like.
- Made CLI be free from MFC and thus easier to build on modern systems.



## 2021-01-08

### Added
- Added CLI to run MPQDraft from the command line without opening the GUI
- Added debugging output functionality to help troubleshoot issues

### Changed
- Upgraded the project from an older Visual Studio version to Visual Studio 2019
- Updated Windows compatibility to Windows 10
- Fixed build configuration issues so the project compiles correctly
- Organized build output into proper Debug and Release folders
- Made Debug builds create a separate executable (MPQDraftD.exe) so you can tell debug and release versions apart



## 2009-09-13

### Changed
- Fixed issue where SEMPQ wizard couldn't select files that don't exist yet (while still requiring existing files for regular patching).
- Made plugin loading more robust - one broken plugin won't prevent other plugins from loading.
- Fixed bug where plugin modules weren't properly linked to their parent plugins.
- Fixed missing data assignment in plugin list display.
- Improved reliability of detecting whether the correct program is being patched by using a more direct comparison method instead of comparing file paths as text.

### Removed
- Removed unnecessary debug logging.



## 2008-08-21
## 2008-04-06
## 2004-08-24
## 2003-07-30
## 2003-03-22
## 2002-12-17



## 2002-05-25

### Added
- Now works with War3 (at least it doesn't give any error messages :-p).
- Now allows you to run MPQDraft on programs that don't use MPQs (so that you can use plugins).

### Changed
- Fixed "failed to distribute map" bug when playing SC Battle.net games.
- Made the patching error messages more descriptive.



## 2002-01-01

### Added
- Initial release.
