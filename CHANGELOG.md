# Changelog

All notable changes to this project from 2009 and onwards will be documented in this file. Listed are a number of old releases (between 2002-01-01 and 2008-08-21) - but that list is not comprehensive. It is unknown what was changed in those releases.

## Unreleased

### Added
- A new kind of plugin. Old plugins keep working. New plugins:
  - can be written in any language that can make Windows DLLs, plain C included, not only C++, and need no extra files to tell Windows what they provide.
  - describe themselves in a short text, so MPQDraft can show them, and refuse one that needs a newer MPQDraft, without running them. They're only run once they're ticked, so a broken one doesn't affect the plugin page until it's used.
  - can have settings, such as a file to read or one to write, some text, a yes or no, or a choice. MPQDraft checks them, remembers them and passes them on, also in SEMPQs. They're shown under the plugin list, and set with the Configure button or with the command line's `--plugin-option`. A setting can be greyed out depending on another, and an image can be shown above them.
  - can give their name, description and settings in several languages, and are told which language to show their own messages in. MPQDraft uses the language it's set to, and a SEMPQ that of the player's Windows.
  - are told the game, its version, the MPQs and the other plugins before the game starts or a SEMPQ is made, and each time the game is about to start, also from a SEMPQ. They can warn about problems, or stop with a message, so a SEMPQ whose plugin doesn't work with the player's version of the game says so instead of starting the game. A plugin that can't be used with a game's version says why in the wizards and on the command line too.
  - can, in the game, list the MPQs open there, the game's as well as the mod's, read a file from each on its own, and be told when one opens or closes, also before it closes, so they can stop using it in time, and when the game exits. They're told whether a launcher started the game, and whether it has started itself again.
  - can replace a function the game calls, such as one that opens a file. Several plugins can replace the same function and still work together, and with the mod. They can also call the game's own Storm under whichever name the game has it.
  - can report errors, warnings and other messages from the game. MPQDraft shows the errors and warnings once the game has ended, a SEMPQ the errors, and the command line prints every message.
- A plugin SDK for plugin authors, released as a zip beside MPQDraft: a guide, the plugin interface, and a sample plugin with its source, which reports the files a game opens. The guide also says how a plugin can work with older versions of MPQDraft. The sample can be used under the MIT license as well as the CDDL, so a plugin started from it can have any license. GitHub builds it with every build, with Visual C++ too, from the SDK as it's released.
- For plugin authors, the command line's new `--plugin-log` keeps what the plugins reported in a file, and `--wait-for-debugger` makes the game wait for a debugger before it loads the plugins. The command line names new plugins by their ID, and writes their warnings before the game starts as it does those from the game. For a game that starts itself again, it says which of the game's processes each message came from.
- For plugin authors, setting `MPQDRAFT_SEMPQ_MESSAGES` to a file makes a SEMPQ write its messages there instead of showing them, so that it can be tested without anyone closing its windows.
- A debug log, for help with a game that won't patch: setting `MPQDRAFT_DEBUG_LOG`, or the command line's new `--debug-log`, has MPQDraft, SEMPQs and the game write what they do, step by step, to a folder. It works in releases, not only in builds for developers.
- Quick launches. The last page of the patch wizard can save the chosen game, MPQs and plugins under a name and an icon, and the first page then lists them, to launch again with one click. The one last selected is selected again next time.
- MPQs, plugins (.qdp) and folders of MPQs dropped on MPQDraft, or opened with it, are added to the patch wizard, which opens straight away. Dropping files on MPQDraft used to do nothing.
- Releases now come with the licenses of Qt, CLI11 and the other libraries MPQDraft is built with.
- For developers, automated tests, which GitHub runs with every build, on Windows and on Linux, where they also check for memory errors and undefined behaviour. They include running a stand-in game through the patcher.
- For developers, most of MPQDraft, including its windows, can now be built and tested on Linux. Only the parts that patch games, make SEMPQs and run the command line's commands need Windows. MPQDraft can also be built without Qt, as its command line alone, which is a much smaller program.

### Changed
- When a game can't be started or patched, MPQDraft, its command line and SEMPQs now all say why, in English: the program can't be found or needs administrator rights, it's a 64-bit program, it doesn't use MPQs, an MPQ or a plugin couldn't be loaded, and which one and why, or the game was never started by its launcher. They used to say only that the patch failed. Problems found inside the game are no longer shown in a window there, but once the game has ended.
- When the game crashes, MPQDraft or the SEMPQ now says so once the game has ended, and names the plugin if the crash was in one, old or new. The details are kept in a log in the temporary folder, which the message names. The game used to show them in a window of its own, and write the log in whatever folder it was in. Other programs the game starts keep their own crash handling.
- Whether a game was patched is no longer guessed from how long it ran. A patched game that's closed within two seconds isn't called a failure, and a game that couldn't be patched is, however long its error stayed on screen.
- Up to 64 MPQs and 32 plugins can now be used at once, instead of 8 of each, and the plugins can bring up to 256 files of their own, instead of 32.
- MPQDraft now opens a mod's MPQs before the game starts, instead of when the game opens its own, so plugins can read the mod as soon as they start.
- Games start a little faster with MPQDraft, as it sets itself up in the game with far fewer steps.
- Releases are no longer packed with Enigma Virtual Box, and MPQDraft starts games in a different way, both of which made antivirus software flag it.
- MPQDraft's files, and the SEMPQs it makes, are now much smaller, and say what they are. A release's files, and the version Windows shows for them, carry the release's own date, rather than the day they were built.
- Standard buttons and dialogs, such as the wizards' Next and Cancel, are now translated in every release, and the patch wizard's last button says Launch in every language. The plugin page, the plugin settings, and the messages about plugins and SEMPQs are now in Swedish, Korean and Chinese too, as are a few texts that never were translated. Some details are still in English: those from the plugins and from Windows, mistakes in a plugin's description, what's wrong with an icon file, and MPQDraft's limits.
- The Swedish and Chinese translations have had some mistakes corrected, and in Swedish, no two buttons on a wizard's page share a shortcut key any longer. The last untranslated messages on the plugin page are now in Swedish, Korean and Chinese.
- That a plugin needs a newer MPQDraft, or that a plugin of the new kind is missing a part it needs, is now said in Swedish, Korean and Chinese too.
- The patch wizard is now wider and less tall, so its welcome text fits without scrolling. The SEMPQ wizard is less tall too, and both now open at the same height.
- The list of games to choose a name from, under Remember Application in the patch wizard, now shows each game's icon.
- Every game in the patch wizard's Detected Games list now has an icon. An application remembered without one has its program's icon, or a blank one if that can't be shown either.
- Under Remember Application in the patch wizard, an application that isn't one of the supported games is shown with its program's icon, unless another icon is chosen for it.
- On the patch wizard's Custom Executable tab, the advanced settings start with a list of the supported games, to fill in the parameters, shunt count and flags with those the Detected Games tab has for the game chosen. Remember Application is no longer a section of the tab, but a button beside the wizard's others, as Add to Quick Launch is, which asks for the name and the icon in a window of its own, and asks before replacing an application that's already listed. An icon can now be chosen for a supported game too, and is then shown instead of the game's. Both buttons have the same icon.
- The help for the shunt count, in every language, now says what 0 and 1 do for games that restart themselves, and which games do. It used to say that Diablo does after checking the CD.
- Below the patch wizard's Detected Games list is the path of the selected game, in full when the mouse is over it, which can be copied by right-clicking it.
- The icon of an application remembered in the patch wizard has to be a PNG, BMP, SVG or ICO file, and can no longer be a JPEG or GIF. A file that MPQDraft can't show is refused as soon as it's chosen.
- The main screen's buttons now underline the letter that can be pressed instead of clicking them, in every language.
- The plugin list now shows each plugin on several lines, with its author and description under its name. Plugins of the new kind have a green icon, and old ones a brown one.
- The options a program is started with, its parameters, shunt count and the two advanced flags, now look the same in the patch wizard and on the SEMPQ wizard's custom tabs. The SEMPQ wizard says Yes or No for a supported game's extended redirection, rather than True or False.
- The SEMPQ wizard now finds what would stop a SEMPQ from being made, such as parameters that are too long, before it starts making it, so it can still be put right. On the command line, such parameters are refused with a message saying so, rather than an internal error, and a game's own settings now count towards how long they can be. Settings left empty no longer take any of that room.
- A plugin that Windows can't load is now refused with Windows' own reason, such as a file that isn't a 32-bit DLL, rather than a guess that it may be missing other files.
- On the command line, `sempq` no longer replaces an existing file unless it's a SEMPQ, so a mistyped `--output` can't wipe another file. The new `--overwrite` replaces any file.
- On the command line, Hellfire is now named `d1x` rather than `d1e`, and The Frozen Throne `war3x` and `wc3x` rather than `war3e` and `wc3e`. Warcraft II BNE can also be named `bne`.
- The README now says which of several MPQs the game takes a file from, how many MPQs and plugins can be used, and which file names MPQDraft can use. The description of old plugins for plugin authors now says what MPQDraft really does with them.
- GitHub only publishes builds of `main` and of releases. Test builds of the latest code are no longer named as if they were releases, and a release can't be published without its notes.
- For developers, MPQDraft is always built with Qt 5, even where Qt 6 is installed, as Qt 6 can't make 32-bit programs for Windows. Built with a MinGW other than MXE, it no longer needs MinGW's own DLLs. Everything is built with the same compiler warnings, which fail the build on GitHub, and the tests check that MPQDraft, its patcher and SEMPQs only use Windows' own DLLs and keep the protections Windows offers against attacks.
- For developers, the parts of MPQDraft that read files from elsewhere, such as plugins, icons and SEMPQs, are now tested with large numbers of damaged and unusual files, on every build on GitHub.
- For developers, releases are always built with the same recorded set of build tools, which can only be changed on purpose, so a release's files can't change because the tools did.
- For developers, the tests now check some of the rules in `docs/design.md`, such as that only the windows use Qt, and that they don't use Windows directly.

### Fixed
- Mods now load in Diablo 1.00, the game as first released, whose Storm library is older than the other games'. The game used to close with "The game does not appear to use MPQs".
- Hellfire and Diablo 1.00 can now be played with mods when "extended redirection" is on, as it is for them in the list of games. They couldn't read their own save files, so heroes couldn't be loaded.

#### Patching games
- Diablo II and Warcraft III can be patched again from the patch wizard, and now also from the command line. MPQDraft patched their launchers instead of the games, so mods gave an error and plugins had no effect. SEMPQs weren't affected.
- Diablo and Hellfire are patched again when started from the patch wizard, as in 2009. The wizard waited for the game to restart itself, so nothing was patched if it didn't.
- SEMPQs for Diablo now also work with versions that don't restart themselves, such as 1.00, where the mod was never loaded. SEMPQs made for it earlier have to be made again.
- Mods now work in Lords of Magic SE, from the patch wizard, the command line and SEMPQs. The game starts itself again through another program, which MPQDraft couldn't follow, so it ran without the mod. SEMPQs made for it earlier have to be made again.
- Mods now load in StarCraft 1.05 and Brood War 1.05 to 1.07, which refused MPQDraft's way of opening MPQs. The game used to close with "the patch MPQs could not be loaded".
- Builds of the games whose Storm library has another name, such as some beta versions, now work fully with mods and plugins.
- A game that loads Storm only once it's running can now be patched. It used to be closed straight away, as if it didn't use MPQs. A game that really doesn't use them now runs as normal, and MPQDraft says so when it has ended.
- Diablo II 1.14 can't be patched with MPQs, as it no longer has a Storm library of its own that MPQDraft can use. MPQDraft now says so instead of starting the game, which used to run without the mod.
- MPQs higher up in the patch wizard's list now take priority over those below them, as the wizard says. Saved lists may need reordering.
- A mod now also reaches the parts of a game that it loads in less common ways, which used to read the game's own files instead of the mod's.
- When a game opens an MPQ that's inside one of its own MPQs, it now gets the mod's copy only if extended file redirection is on, as with other files. It used to depend on how the game was built.
- A mod's MPQs no longer stop working when a plugin opens and closes an MPQ of its own as it starts, or when the game closes an MPQ in a way MPQDraft didn't expect.
- A mod's files can still be read while the game is closing. MPQDraft used to close the mod as soon as the game began to exit, so a game still busy then could get its own files instead, or crash.
- A game with unusual, packed or protected program files no longer crashes while MPQDraft patches it, as in 2009, and no longer misses some of MPQDraft's changes.
- Games that look up certain system or Storm functions while patched no longer crash, and get what Windows would give them.
- A game started by a launcher with a shunt count is now patched once it has started itself again, as for a game started directly, rather than as soon as the launcher starts it and again after that.
- "Do not inject into child processes" together with a shunt count is now refused with an explanation, in MPQDraft, on the command line and when making a SEMPQ. The two can't work together, and the game used to start without the mod, with no error. With that option, a program the game starts is also no longer given the mod when the game finds the function that starts it in an unusual way.
- With "Do not inject into child processes", a game that restarts itself, such as Hellfire or Diablo 1.09, is now still patched, and only other programs it starts are left alone. The game used to run without the mod, with no error.
- A patched game can start 64-bit programs of its own again, such as a helper or a launcher. MPQDraft closed them as soon as they started.
- MPQDraft no longer keeps waiting while another program the game started, such as a helper, runs on after the game has closed.
- MPQDraft and SEMPQs no longer leave files behind in the temporary folder, such as a copy of their patcher each time a game is started. Each run keeps its files in a folder of its own, and what a run that was ended, or whose helper is still running, left behind is deleted the next time MPQDraft or a SEMPQ starts.
- A game given by its short name, through a junction or from a substituted drive is now patched, rather than started without the mod.
- A game is no longer started with how MPQDraft or the SEMPQ itself was started, such as minimized from a shortcut, or with the command line's output redirected to a file.
- MPQDraft could miss an installed game, or take a wrong folder for it, when the game's folder was stored in the registry in an unusual way.
- Starting a game while one started earlier, by another MPQDraft or SEMPQ, is still running could in rare cases crash MPQDraft or change the mod under the running game. Each game now keeps its own.
- Two rare failures while a game is being started are now handled properly. They could close something else that MPQDraft, or a patched game starting another program, had open, or start the game in a state where it crashed.
- A program that starts MPQDraft's patcher without everything it needs, such as without a game to patch, now gets an error instead of crashing.
- SEMPQs, and MPQDraft itself, no longer ask for administrator rights, or start the game as administrator, when their name has words like "Patch", "Update" or "Setup" in it.

#### SEMPQs
- A SEMPQ for Diablo II or Warcraft III with the launcher as its program now patches the game, as one made from the list of games does, also when it was made on a computer without the game, or from another folder on the command line. Where the player has no game beside the launcher, the launcher is patched, rather than the SEMPQ failing.
- A SEMPQ now starts the game in the game's own folder, as MPQDraft does, instead of in the SEMPQ's folder.
- A SEMPQ given the program it starts by a relative path, such as just the game's file name, now looks for it beside the SEMPQ, so a mod put in the game's folder works wherever it's started from.
- A SEMPQ now finds the game when the registry has a leftover entry for the current user and the right one for the computer.
- SEMPQs for a program picked by its path now keep their shunt count, which was always saved as 0.
- SEMPQs made on the command line for a game from the list now use that game's own file redirection setting unless told otherwise, and the shunt count given, rather than the game's own. Those for Diablo II used to get a redirection setting the game isn't meant to have.
- SEMPQs that find the program by its full path in the registry (`--full-path`) can be made again without file names, which are no longer used, nor decide which plugins can be used. On the command line, `--exe-file`, `--target-file` and `--full-path` without `--reg-key` and `--reg-value` are now refused, rather than ignored.
- A SEMPQ now ends with an error code when it didn't patch the game, so a script that starts it can tell.
- A SEMPQ that's been cut short or damaged, such as by a download that didn't finish, now says it's corrupted in more cases, rather than crashing. One whose path is too long, or has letters Windows can't use there, says so, rather than that it's corrupted. A SEMPQ with a very large MPQ no longer says it's corrupted when it's started.
- A SEMPQ now says so if its patcher can't be loaded, such as when antivirus software has removed it, instead of crashing.
- A SEMPQ whose plugins carry MPQ files of their own can no longer load one of those in place of its own mod.
- Making a SEMPQ that fails or is cancelled no longer leaves a broken file behind, and a file that already had the SEMPQ's name is left as it was. A SEMPQ whose list of plugin files couldn't be written, such as on a full disk, is no longer reported as made.
- A SEMPQ can no longer be saved over its own MPQ, icon or plugin files, or over the game it starts, which used to destroy them, nor under a name that doesn't end in `.exe`, which Windows wouldn't run.
- An MPQ of 4 GB or more is now refused for a SEMPQ, rather than a SEMPQ being made with only part of it.
- SEMPQ icons that can't be used, such as damaged ones, ones that aren't .ico files, or ones larger than 8 MB, are refused with a clear message as soon as they're chosen, rather than when the SEMPQ is made, or MPQDraft closing. A custom icon now replaces the default icon, rather than being added beside it.
- SEMPQs no longer contain a few stray bytes of whatever was in MPQDraft's memory when they were made.

#### Wizards
- The patch wizard no longer stays on screen, not responding, for as long as the game runs. MPQDraft's windows are hidden until the game has ended, and anything that went wrong in the game is shown then.
- If the game can't be started from the patch wizard, or a plugin isn't ready, the wizard now stays open, so what's wrong can be changed without entering everything again. Both wizards ask the plugins whether they're ready before starting the game or making the SEMPQ, rather than not at all, or once the game was already running.
- A folder added to the patch wizard's MPQ list stays in the list again, with its MPQs listed under it, as in 2009. MPQs added to the folder or removed from it show up the next time. An MPQ can be moved out of its folder to change where it's loaded, and stays in the folder as well.
- MPQs and plugins that are missing, such as on a drive that isn't connected, or plugins that fail to load, now stay in the wizards' lists with their ticks, rather than being forgotten. A ticked MPQ that's missing keeps the wizard from going on, and says so, as the game would otherwise start without part of the mod.
- Adding an MPQ or plugin that's already in the list ticks it, as in 2009, instead of doing nothing.
- After an MPQ is dragged to another place in the list, Move Up and Move Down now move that MPQ, rather than another one.
- The MPQ page now says at once why Next is disabled, such as when too many MPQs are ticked.
- Diablo II Mod Manager files (.d2m), which are MPQs, can be picked in the wizards and added from a folder again, as in 2009.
- In the patch wizard's list of games, a game can no longer be remembered without its program, removing or resetting one no longer leaves Next enabled with nothing selected, and "Remember Application" can save the program remembered last time without editing its path first.
- In the patch wizard, a program typed by a path relative to MPQDraft's own folder is now started and patched, and remembered by its full path.
- Programs remembered in the patch wizard under a name with a slash, such as "AC/DC", now come back under that name. A supported game remembered without an icon keeps the game's own icon, and another program is listed without one, rather than with the icon for a missing file.
- Games picked with a Browse button now start in the right folder, and SEMPQs made this way now find their game. Extended redirection is off for them again, as in 2009.
- The SEMPQ wizard no longer turns extended redirection back on when switching tabs, no longer forgets a custom target's extended redirection or a custom registry entry's shunt count, and its Custom Registry tab now fills in the selected game's shunt count.
- The SEMPQ wizard now says straight away when the custom target is only spaces, rather than failing on its last page.
- The SEMPQ name box now stops at the length a SEMPQ can hold, which is fewer letters in Chinese, Japanese or Korean. Longer names used to be cut off without warning, sometimes in the middle of a letter.
- The SEMPQ wizard no longer refuses to save in folders such as Desktop or Documents when Windows has marked them read-only, which it does to folders with a custom look.
- The SEMPQ wizard no longer reads its pages and asks plugins for their files in the background while it writes the SEMPQ, which could crash MPQDraft or a plugin, and no longer redraws its list of steps hundreds of times while it copies a large MPQ.
- Pictures and icons are no longer tiny next to the text on high-resolution screens.

#### Plugins
- Plugins that can't be used with the chosen game are greyed out, with the reason in red, as the original MPQDraft did by hiding them. A plugin can say which games it's for, or refuse a game's program when asked. The command line refuses such plugins.
- The plugin list shows each plugin's version and file name again, so two versions of a plugin can be told apart.
- On the plugin page, removing a plugin now updates whether the wizard can go on, Configure opens the plugin that's selected, rather than another one that was clicked last, and a plugin that couldn't be added is refused again, with its reason, when it's added again, rather than seeming to have been added.
- Plugins that come with DLLs of their own, beside them, now load, rather than failing because Windows looked for those DLLs in the game's folder. This works in SEMPQs too, where plugins' files now keep their names.
- A plugin that can't give the files it needs now stops the game from starting, or the SEMPQ from being made, with its reason, instead of running without them.
- A plugin that gives two of its files the same number, or two plugins that would mix up each other's files, such as two copies of the same plugin, are now refused, with the reason. The game, and above all a SEMPQ, got the wrong file's contents, with no error.
- An old plugin that reports the wrong number of files can no longer crash MPQDraft, one that can't say how many files it needs is refused, as in 2009, and one that doesn't fill in all of its file details no longer makes the game close.
- Old plugins are only asked for their files once they've said they're ready, right before the game is started or the SEMPQ is made, as the plugin interface has always said, rather than each time the selection changes.
- Old plugins are again only started in the game, as in 2009, and not also asked their name and number there, which some might not expect.
- On Linux, with Wine, replacing a new plugin's file while a wizard is open, such as by building the plugin again, no longer crashes MPQDraft.
- An old plugin that crashes MPQDraft as it's loaded no longer crashes it every time the plugin page opens after that. It's listed as having crashed, without being loaded, until it's removed or added again.

#### Command line
- The command line now shows its output and errors in the terminal it's started from. Before, they were only seen when sent to a file. Letters outside English in them are now readable.
- A command given to MPQDraft in a shortcut, or from anywhere else without a terminal, now shows why it failed in a message box, rather than failing without a word. Mistakes in a command are printed as errors.
- `patch` no longer needs an MPQ or a plugin, as the patch wizard doesn't.
- Relative paths now work from any folder.
- Using more MPQs or plugins than MPQDraft can load now gives a clear error, instead of crashing the game.
- Making a SEMPQ in a folder that can't be written to now fails at once, rather than after a long wait.

#### Names and paths
- Games, mods and plugins in folders with non-English letters now work, also when dropped on MPQDraft. If a name can't be used with the system's language settings, MPQDraft now says so.
- On Japanese, Chinese and Korean Windows, names that end in certain letters are no longer mistaken. A game's launcher, such as Diablo II's, and a SEMPQ's program given by a relative path, are found in folders whose name ends in them, a SEMPQ whose name ends in one isn't refused for not ending in .exe, and plugin files with such letters keep their names. File names with such letters are no longer mistaken for others that differ only in case.
- Very long paths and game parameters no longer cause crashes. Paths that are too long now give a clear error.

#### Builds for developers
- Debug builds now close and delete their log properly, and no longer crash, or write a garbled line, on a very long log line, name or path.
- MPQDraft now refuses a plugin or SEMPQ whose file was cut short, such as by a download that didn't finish, rather than taking it to have what was cut off.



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
