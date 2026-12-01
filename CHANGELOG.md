# Changelog

All notable changes to this project from 2009 and onwards will be documented in this file. Listed are a number of old releases (between 2002-01-01 and 2008-08-21) - but that list is not comprehensive. It is unknown what was changed in those releases.

## Unreleased

### Added
- A debug log, for help with a game that won't patch: setting `MPQDRAFT_DEBUG_LOG`, or the command line's new `--debug-log`, has MPQDraft, SEMPQs and the game write what they do, step by step, to a folder. It works in releases, not only in builds for developers.
- Releases now come with the licenses of Qt and CLI11, which MPQDraft is built with, beside the exe.
- MPQDraft can be built without Qt, as its command line alone, which is a much smaller program.
- MPQs, plugins (.qdp) and folders of MPQs dropped on MPQDraft, or opened with it, are added to the patch wizard, which opens straight away.
- Automated tests, which run with every build on GitHub. These include running a stand-in game through the patcher.
- For developers, most of MPQDraft, including its windows, can now be built and tested on Linux as well, which GitHub does with every build. Only the parts that patch games, make SEMPQs and run the command line's commands need Windows.
- A new kind of plugin, which can be written in any programming language that can make Windows DLLs, not only C++. Existing plugins keep working. New plugins can also stop the game with their own message, without MPQDraft adding a second error, and be told when the game exits. They can be written in plain C, and need no extra files to tell Windows what they provide. They describe themselves in a short text, so MPQDraft can tell what they are, and refuse one that needs a newer MPQDraft, without running them. MPQDraft only runs them once they're ticked, so a broken one doesn't affect the plugin page until it's used. They're also told which language to show their own messages in. Before the game starts or a SEMPQ is made, they're told the game, its version, the MPQs and the other plugins, and can stop with errors or warn about problems. In the game, they're told the game, its version and the other plugins too, and can list the MPQs open in the game, the game's own as well as the mod's, read a file from each on its own, such as to combine files that several MPQs have, and be told when one opens or closes. They can also be told when the game's first window is shown, rather than having to wait for it themselves. From inside the game, they can report errors, warnings and other messages back to MPQDraft. When the game has ended, MPQDraft or the SEMPQ shows the errors, such as why a plugin stopped the game, and the command line prints every message. They can also have MPQDraft replace a function the game calls, such as one that opens a file, with one of their own. Several plugins can then replace the same function and still work together, and with the MPQs of the mod. A plugin can say that it needs another plugin, has to start after it, or doesn't work with it, and MPQDraft then starts them in the right order, or tells the user why they can't be used together. Plugins can also offer functions of their own to other plugins, so one plugin can do a job that several others build on. In the game, they're also told whether a launcher started it, and whether the game has started itself again. They can also prepare each time the game is about to be started, before any of it runs, and stop it from starting with a message. This works in SEMPQs too. A plugin that's only for some versions of a game is also asked about the game each time it's about to be started. So a SEMPQ whose plugin doesn't work with the player's version of the game now says so, instead of starting the game.
- Settings for the new kind of plugin. A plugin describes its settings, such as a file to use, some text, a yes or no, or a choice, and MPQDraft checks them and passes them on, including in SEMPQs. MPQDraft remembers them and shows them under the plugin list. They're set with the plugin page's Configure button, or on the command line with `--plugin-option`.
- A plugin SDK for plugin authors, released as a zip beside MPQDraft: a guide, the plugin interface, and a sample plugin with its source, which reports the files a game opens. The sample can be used under the MIT license as well as the CDDL, so a plugin started from it can have any license.
- For plugin authors, the command line's new `--plugin-log` keeps what the plugins reported in a file.
- For plugin authors, the command line's new `--wait-for-debugger` makes the game wait for a debugger before it loads the plugins, so a plugin can be followed from its very start.
- New plugins can give their name, description and settings in several languages, and MPQDraft shows them in the language it's set to. A SEMPQ uses the language of the player's Windows.
- When a plugin crashes in the game as it starts, or while MPQDraft is telling it of something, MPQDraft or the SEMPQ now says which plugin it was once the game has ended, instead of the game just disappearing. This also works for old plugins.

### Changed
- For developers, GitHub runs the tests on Windows with ctest, judging them the same way as everywhere else, rather than with a script of its own. It also builds the plugin SDK's sample from the SDK as it's released, with both its scripts, and has the released MPQDraft make a SEMPQ with the one Visual C++ built.
- The options a program is started with, its parameters, shunt count and the two advanced flags, are now laid out the same in the patch wizard and on both of the SEMPQ wizard's custom tabs. Beside a supported game's extended redirection, the SEMPQ wizard now says Yes or No, in the wizard's language, rather than True or False.
- For developers, more of making a SEMPQ is the same on every system, and tested on Linux too: reading its icon and how far along it is. The icon file is read once, so the SEMPQ gets the icon that was checked, even if the file changes while it's made.
- A plugin that Windows can't load is now refused with Windows' own reason, such as a file that isn't a 32-bit DLL, rather than a guess that it may be missing other files.
- For developers, paths are taken apart in one place, a letter at a time, so the letters in Japanese, Chinese and Korean names that look like a backslash are no longer mistaken for one. Its tests run on every system, also Linux, rather than only on Japanese Windows.
- For developers, the automated tests, their plugins and stand-in games, and the plugin SDK's sample are built with the same compiler warnings as MPQDraft, in C as well as C++, and CI fails on any of them.
- For developers, the GUI and the command line find a supported game, build a SEMPQ's target, tell plugins what they'll be used with, and start a game, the same way, in one place. A SEMPQ for a registry entry that's a supported game's now tells the plugins that game, wherever the entry came from.
- For developers, a SEMPQ's settings are written and read in one place, the same on every system, and tested on Linux too. Settings left empty no longer take any of the room a SEMPQ has for them.
- For developers, GitHub also builds MPQDraft on Linux with checks for memory errors and undefined behaviour, and runs the tests with them.
- The SEMPQ wizard now finds what would stop a SEMPQ from being made, such as parameters that are too long, before it starts making it, so it can still be put right. On the command line, a game's own settings now count towards how long the parameters can be.
- For developers, the automated tests no longer depend on how long the stand-in game runs, so a busy computer can't make them fail, and they finish sooner.
- The debug log can now be read while the game runs, and each process's log has its process ID in its name, rather than MPQDraft pausing briefly so that two don't get the same name.
- For developers, MPQDraft built with a MinGW other than MXE no longer needs MinGW's own DLLs on the computer it runs on, and the automated tests check that MPQDraft, its patcher and SEMPQs only use Windows' own DLLs, and keep the protections Windows offers against attacks.
- For developers, the automated tests on GitHub no longer depend on files from the build that aren't sent to Windows, give up on a test that hangs rather than waiting for hours, and a release now also waits for the Linux build. The Linux build installs Qt's own translations, and CI refuses to build without them.
- For plugin authors, the plugin SDK's sample plugin is now built with Visual C++ with every build on GitHub, so it's known to build with it.
- For developers, an automated test that stops partway is now counted as failed, even when it ends without an error, and the tests' results are shown when run on Linux too.
- The automated build on GitHub uses fixed versions of the tools it runs, and only publishes builds of `main` and of releases. Builds of other branches keep only their plain exe.
- MPQDraft is always built with Qt 5, even on a computer that also has Qt 6, as Qt 6 can't make 32-bit programs for Windows.
- MPQDraft's exe is smaller, as it no longer includes support for image formats it doesn't use. The licenses of the libraries that remain in it now come with it too.
- Test builds of the latest code are no longer named as if they were releases, and a release can no longer be published without its notes.
- For plugin authors, a mod's MPQs now close in the reverse of the order they opened in, when the game closes all of its own.
- Games start a little faster with MPQDraft, as it sets itself up in the game with far fewer steps.
- The README now says which of several MPQs the game takes a file from, how many MPQs and plugins can be used, and which file names MPQDraft can use. The description of old plugins for plugin authors now says what MPQDraft really does with them.
- When the game crashes, MPQDraft or the SEMPQ now says so once the game has ended, and names the plugin if the crash was in one, even when it's in the plugin's own code rather than while MPQDraft called it. Each crash's details are kept in a log in the temporary folder, which the message names. The game used to show the details in a window of its own, and write the log in whatever folder it was in. Other programs the game starts now keep their own crash handling.
- A release's files, and the version Windows shows for them, now carry the release's own date, rather than the day they happened to be built.
- When a game can't be started or patched, MPQDraft, its command line and SEMPQs now say why, in English: the program can't be found or needs administrator rights, it's a 64-bit program, it doesn't use MPQs, an MPQ or a plugin couldn't be loaded, or the game was never started by its launcher. They used to say only that the patch failed. Problems found inside the game are no longer shown in a window there, but once the game has ended, together with what the plugins reported.
- Whether a game was patched is no longer guessed from how long it ran. A patched game that's closed within two seconds isn't called a failure, and a game that couldn't be patched is, however long its error stayed on screen.
- On the command line, `sempq` no longer replaces an existing file unless it's a SEMPQ, so a mistyped `--output` can't wipe another file. The new `--overwrite` replaces any file.
- Up to 64 MPQs and 32 plugins can now be used at once, instead of 8 of each, and the plugins can bring up to 256 files of their own, instead of 32.
- When an MPQ can't be loaded in the game, the error now names the MPQ and says why.
- MPQDraft now opens a mod's MPQs before the game starts, instead of when the game opens its own, so plugins can read the mod as soon as they start.
- MPQDraft now starts games in a way that antivirus software is less likely to flag as suspicious.
- MPQDraft's files, and the SEMPQs it creates, are now much smaller and say what they are, which also makes antivirus software less likely to flag them.
- Standard buttons and dialogs, such as the wizards' Next and Cancel buttons, are now translated in every release.
- The patch wizard is now wider and less tall, so its welcome text fits without scrolling.
- Releases are no longer packed with Enigma Virtual Box, which made many antivirus programs flag MPQDraft.
- The plugin page's new messages, the plugin settings and the warning about missing MPQs are now translated into Swedish, Korean and Chinese.
- Messages about plugins and SEMPQs, such as why a plugin can't be loaded or used with another, why a setting's value is wrong, or why a SEMPQ can't be made, are now in Swedish, Korean and Chinese too, as is the message that a SEMPQ was made. Some details are still in English: those from the plugins themselves and from Windows, mistakes in a plugin's description, what's wrong with an icon file, and MPQDraft's limits.
- MPQDraft, its command line and SEMPQs now start games in the same way, so they say the same things when a game can't be started or patched.
- The automated tests that don't need MPQDraft's windows now also run on the build without them, and on GitHub every test is run, also new ones, from the same list the build has.

### Fixed
- A plugin that couldn't be added is refused again, with the same reason, when it's added again, rather than seeming to have been added.
- For plugin authors, a plugin can no longer report a problem in another plugin's name while MPQDraft asks the plugins whether they're ready, such as from a thread of its own that's still running.
- An MPQ that a game opens from inside another can no longer, rarely, leave the mod's MPQs closed, when another part of the game closes its last MPQ at the same moment. If the mod's MPQs were closed then, they're opened again first, as with the game's other MPQs.
- On Japanese, Chinese and Korean Windows, a game's launcher, such as Diablo II's, is now found in a folder whose name ends in certain letters, and file names with such letters are no longer mistaken for others that differ only in case.
- A game or plugin that looks up one of the functions MPQDraft replaces now gets what Windows would give it: nothing for a name in the wrong case, and MPQDraft's own function when it's looked up by number.
- For plugin authors, a plugin that replaces one of Storm's functions now does so also in games whose Storm has another name, such as StormAE.dll, and the sample plugin works in them. Replacing a function now takes the function as a `FARPROC`, so plain C compilers no longer warn about it, and the plugin interface says it needs C99 or later.
- For plugin authors, the sample plugin now reports and filters file names with letters beyond English ones correctly, converting between the game's text and MPQDraft's, as the guide says a plugin has to.
- On the command line, `patch` no longer needs an MPQ or a plugin, as the patch wizard doesn't.
- A command given to MPQDraft in a shortcut, or from anywhere else without a terminal, now shows why it failed in a message box, rather than failing without a word. Mistakes in a command are now printed as errors, and a very long message is now written whole to the debug log.
- On the command line, `--debug-log` now takes a folder whose name has letters beyond English ones, which it used to say didn't exist, or could close MPQDraft over.
- A few texts in the SEMPQ wizard and on the plugin page, such as the title of the dialog for choosing the program, are now translated, and a missing MPQ whose name looks like formatting is shown as it is.
- When a SEMPQ's program is found in the registry by its full path, the file names, which aren't used then, no longer decide which plugins can be used. On the command line, `--exe-file`, `--target-file` and `--full-path` given without `--reg-key` and `--reg-value` are now refused, rather than ignored.
- In the patch wizard, "Remember Application" can now save the program the wizard remembered from last time, without editing its path first.
- In the patch wizard, removing or resetting a remembered program in the list of games no longer leaves Next enabled with nothing selected.
- In the patch wizard, a program typed by a path relative to MPQDraft's own folder is now started and patched, and remembered by its full path.
- A plugin that failed to load no longer gets a tick that can't be removed when the plugin page is shown again, which counted as a selected plugin, though the game was started, or the SEMPQ made, without it. A plugin that failed to load or wasn't found is tried again when the page is shown again, or when it's added again.
- Old plugins are only asked for their files once they've said they're ready, right before the game is started or the SEMPQ is made, as the plugin interface has always said, rather than each time the selection changes. When MPQDraft refuses a new plugin's files, it no longer shows a reason the plugin gave for something else, and a plugin's reason that isn't valid text isn't shown.
- A SEMPQ now ends with an error code when it didn't patch the game, so a script that starts it can tell. A SEMPQ whose path is too long, or has letters Windows can't use there, now says so, rather than that it's corrupted, and a damaged SEMPQ says it's corrupted rather than crashing.
- On the command line, making a SEMPQ in a folder that can't be written to now fails at once, rather than after a long wait.
- An MPQ of 4 GB or more is now refused for a SEMPQ, rather than a SEMPQ being made with only part of it, and an icon file larger than 8 MB is refused, rather than MPQDraft closing when one is chosen.
- The files MPQDraft and SEMPQs make for a game's reports, and the files used while making a SEMPQ or running the command line, are now kept in the run's own temporary folder, so they're deleted later when MPQDraft was ended while a game ran. A plugin's settings are no longer written to the current folder when no temporary folder can be made.
- A SEMPQ for Diablo II or Warcraft III with the launcher as its program now patches the game, also when it was made on a computer without the game, or from another folder on the command line. Where the player has no game beside the launcher, the launcher is patched, rather than the SEMPQ failing.
- A game given by its short name, through a junction or from a substituted drive is now patched, rather than started without the mod.
- On Japanese, Chinese and Korean Windows, a SEMPQ whose name ends in certain letters is no longer refused for not ending in .exe, a SEMPQ in a folder whose name ends in such a letter is made in that folder, and a plugin's file whose name has such a letter is unpacked under its own name.
- A game is no longer started with how MPQDraft or the SEMPQ itself was started, such as minimized from a shortcut, or with the command line's output redirected to a file.
- For plugin authors, when a plugin opens or closes an MPQ as it's told of another, the other plugins are now told of the two in the order they happened.
- When two of a game's threads crash at nearly the same time, the first crash is now still reported, rather than the game being ended before its report was written.
- In a game without Storm, a plugin that brings Storm in now has the mod's MPQs open as it starts, and its own use of Storm sees them.
- A game that loads Storm late, or never, could hang when two of its threads loaded DLLs at the same moment.
- Files that MPQDraft and SEMPQs unpack while a game runs are now kept in a folder of their own in the temporary folder. If a program the game started is still running when MPQDraft or the SEMPQ closes, what it still uses is deleted the next time MPQDraft or a SEMPQ starts, rather than being left behind.
- A SEMPQ with a very large MPQ no longer says it's corrupted when it's started, as it no longer has to load all of itself to find its plugins.
- On Japanese, Chinese and Korean Windows, a SEMPQ whose program is given by a relative path now finds it in a folder whose name ends in certain letters, and plugin files whose names have such letters keep their names in a SEMPQ.
- When a game fails to open one of its files just as the mod's MPQs are loaded again, it now gets the real reason, rather than one that the plugins left behind.
- With "do not inject into child processes", a program the game starts is no longer given the mod when the game finds the function that starts it in an unusual way.
- A plugin that fails as it starts in the game is no longer unloaded while functions it replaced still lead to it, which could crash the game as it closed.
- For plugin authors, a plugin is no longer told of an MPQ opening or closing while MPQDraft still holds its lock, when one of the plugin's functions that replaces one of the game's opened or closed it. The guide now says what such functions mustn't wait for, and that `GetProcAddress` can't be replaced, as replacing it would have hidden the plugin's other replacements from the game.
- For plugin authors, a plugin is no longer told of MPQs opening or closing once it's been told the game is exiting, and what plugins are told about the game stays readable while the game's DLLs are unloaded.
- A SEMPQ can now be saved in a folder with a very long path, as long as the SEMPQ's own path isn't too long.
- For plugin authors, a very long message from a plugin that's checked before the game starts is now cut short, rather than sometimes replaced by one saying it isn't valid text.
- Plugins can now bring all 256 files of their own, as the plugins themselves are no longer counted among them.
- For plugin authors, a plugin that needs a later MPQDraft is now always told so, rather than about something else in its description this MPQDraft doesn't know, and keys under a choice that aren't a language are skipped, so later versions can add them.
- A new plugin that's only for some games can no longer be used with Warcraft III unless it's for Reign of Chaos or The Frozen Throne.
- On the command line, a SEMPQ's parameters that are too long to fit are now refused with a message saying so, rather than an internal error, and `--plugin-option` without `--plugin` is an error, rather than being ignored.
- MPQs and plugins dropped on MPQDraft are no longer ignored when their name or folder has letters such as å.
- The SEMPQ wizard now says straight away when the icon isn't an .ico file, or the custom target is only spaces, rather than failing on its last page.
- When a SEMPQ's icon can't be used, the message now shows the icon's name right when it has letters such as å.
- After an MPQ is dragged to another place in the list, Move Up and Move Down now move that MPQ, rather than another one.
- On the plugin page, removing a plugin now updates whether the wizard can go on, a missing plugin is no longer listed again each time the page is shown, and Configure opens the plugin that's selected, rather than another one that was clicked last.
- The SEMPQ wizard no longer forgets a custom target's extended redirection, or a custom registry entry's shunt count and extended redirection, when a game was selected last time.
- The patch wizard asks the plugins whether they're ready before it starts the game again, rather than once the game is already running, so a plugin that isn't ready stops the game from starting.
- MPQDraft could miss an installed game, or take a wrong folder for it, when the game's folder was stored in the registry in an unusual way.
- A game whose files are packed or built in an unusual way could miss some of MPQDraft's changes, or, rarely, crash while MPQDraft set itself up, if the game was running something else at the same time.
- A SEMPQ given the program it starts by a relative path, such as just the game's file name, now looks for it beside the SEMPQ, so a mod put in the game's folder works wherever it's started from. It used to look in whatever folder it happened to be started in.
- An old plugin that crashes MPQDraft as it's loaded no longer crashes it every time the plugin page opens after that. It's listed as having crashed, without being loaded, until it's removed or added again.
- The plugin page no longer runs new plugins only to show them, even those ticked last time. They're asked whether they can be used with the game once Launch or Create SEMPQ is pressed.
- MPQDraft no longer keeps waiting, with its files left behind, while another program the game started, such as a helper, runs on after the game has closed.
- A game started by a launcher with a shunt count is now patched once it has started itself again, as for a game started directly, rather than as soon as the launcher starts it and again after that.
- A mod's files can now still be read while the game is closing. MPQDraft used to close the mod as soon as the game began to exit, so a game still busy then could get its own files instead, or crash.
- The SEMPQ wizard no longer redraws its list of steps hundreds of times while it copies a large MPQ.
- A game that loads Storm only once it's running can now be patched. It used to be closed straight away, as if it didn't use MPQs. A game that really doesn't use them now runs as normal, and MPQDraft says so when it has ended.
- A mod now also reaches the parts of a game that it loads in less common ways, which used to read the game's own files instead of the mod's.
- An old plugin that doesn't fill in all of its file details no longer makes the game close, by having one of its data files started as a plugin.
- A program that starts MPQDraft's patcher without everything it needs, such as without a game to patch, now gets an error instead of crashing.
- MPQDraft no longer keeps a copy of a SEMPQ's icon in memory each time it makes a SEMPQ with one.
- A SEMPQ whose list of plugin files couldn't be written, such as on a full disk, is no longer reported as made. It couldn't have found its plugins.
- An old plugin that can't say how many files it needs in the game is now refused, as in 2009, instead of being used without its files.
- Pictures and icons are no longer tiny next to the text on high-resolution screens.
- A plugin that gives two of its files the same number, or gives one the number of the plugin itself, is now refused with the reason. In the game, and above all in a SEMPQ, the plugin got the wrong file's contents, with no error.
- A SEMPQ can no longer be saved under a name that doesn't end in `.exe`, which Windows wouldn't run. The wizard marks the name, and the command line says so.
- A SEMPQ's custom icon now replaces the default icon, rather than being added beside it, so the SEMPQ has only the one icon for Windows to show.
- A SEMPQ that's been cut short or damaged, such as by a download that didn't finish, is now noticed in more cases, instead of crashing when it's started.
- SEMPQs no longer contain a few stray bytes of whatever was in MPQDraft's memory when they were made.
- Two rare failures while a game is being started are now handled properly. They could close something else that MPQDraft, or a patched game starting another program, had open, or start the game in a state where it crashed.
- Starting a game while one started earlier, by another MPQDraft or SEMPQ, is still running could in rare cases crash MPQDraft or change the mod under the running game. Each game now keeps its own.
- "Do not inject into child processes" together with a shunt count is now refused with an explanation, in MPQDraft, on the command line and when making a SEMPQ. The two can't work together, and the game used to start without the mod, with no error.
- A patched game can start 64-bit programs of its own again, such as a helper or a launcher. MPQDraft closed them as soon as they started.
- The patch wizard no longer stays on screen, not responding, for as long as the game runs. MPQDraft's windows are hidden until the game has ended, and anything that went wrong in the game is shown then.
- If the game can't be started from the patch wizard, the wizard now stays open, so what's wrong can be changed without entering everything again.
- The SEMPQ wizard no longer reads its pages and asks plugins for their files in the background while it writes the SEMPQ, which could crash MPQDraft or a plugin.
- Making a SEMPQ that fails or is cancelled no longer leaves a broken file behind, and a file that already had the SEMPQ's name is left as it was. It used to be replaced as soon as MPQDraft started writing.
- A SEMPQ can no longer be saved over its own MPQ, icon or plugin files, or over the game it starts. Saving it over its MPQ used to destroy the MPQ.
- When a game opens an MPQ that's inside one of its own MPQs, it now gets the mod's copy only if extended file redirection is on, as with other files. It used to depend on how the game was built. Plugins are now told of such MPQs either way.
- MPQDraft and SEMPQs no longer leave a copy of their patcher in the temporary folder each time a game is started. Making a SEMPQ no longer leaves one there until MPQDraft is closed.
- Builds of the games whose Storm library has another name, such as some beta versions, now work fully with mods and plugins.
- SEMPQs made on the command line for a game from the list now use that game's own file redirection setting, unless told otherwise. Those for Diablo II used to get a setting the game isn't meant to have.
- SEMPQs for Diablo II and Warcraft III made from the launcher's path now patch the game, as those made from the list of games do.
- A SEMPQ now starts the game in the game's own folder, as MPQDraft does, instead of in the SEMPQ's folder.
- SEMPQs for a program picked by its path now keep their shunt count, which was always saved as 0.
- SEMPQs that find the program by its full path in the registry (`--full-path`) can be made again without also giving file names.
- A SEMPQ now finds the game when the registry has a leftover entry for the current user and the right one for the computer.
- A SEMPQ now says so if its patcher can't be loaded, such as when antivirus software has removed it, instead of crashing.
- Diablo II and Warcraft III can be patched again from the patch wizard, and now also from the command line. MPQDraft patched their launchers instead of the games, so mods gave an error and plugins had no effect. SEMPQs weren't affected.
- Mods now load in StarCraft 1.05 and Brood War 1.05 to 1.07, which refused MPQDraft's way of opening MPQs. The game used to close with "the patch MPQs could not be loaded".
- MPQs higher up in the patch wizard's list now take priority over those below them, as the wizard says. Saved lists may need reordering.
- Games, mods and plugins in folders with non-English letters now work. If a name can't be used with the system's language settings, MPQDraft now says so.
- Games picked with a Browse button now start in the right folder, and SEMPQs made this way now find their game.
- Relative paths on the command line now work from any folder.
- Using more MPQs or plugins on the command line than MPQDraft can load now gives a clear error, instead of crashing the game.
- Very long paths and game parameters no longer cause crashes. Paths that are too long now give a clear error.
- A plugin that reports the wrong number of files can no longer crash MPQDraft.
- Plugins that can't be used with the chosen game are greyed out, with the reason, as the original MPQDraft did by hiding them. A plugin can say which games it's for, or refuse a game's program when asked. The command line refuses such plugins.
- Plugins that come with DLLs of their own, beside them, now load, rather than failing because Windows looked for those DLLs in the game's folder. This works in SEMPQs too, where plugins' files now keep their names.
- A plugin that can't give the files it needs now stops the game from starting, or the SEMPQ from being made, with its reason, instead of running without them.
- MPQs and plugins that are missing, such as on a drive that isn't connected, or plugins that fail to load, now stay in the wizards' lists with their ticks, rather than being forgotten. A ticked MPQ that's missing keeps the wizard from going on, and says so, as the game would otherwise start without part of the mod.
- The MPQ page now says at once why Next is disabled, such as when too many MPQs are ticked.
- The plugin list shows each plugin's version and file name again, so two versions of a plugin can be told apart, and its author and description when pointed at.
- The patch wizard's last button now says Launch in every language, not only in English.
- A SEMPQ whose plugins carry MPQ files of their own can no longer load one of those in place of its own mod.
- A mod's MPQs no longer stop working when a plugin opens and closes an MPQ of its own as it starts, or when the game closes an MPQ in a way MPQDraft didn't expect.
- The SEMPQ wizard now checks that plugins are ready before making a SEMPQ, as the patch wizard does. A plugin that isn't ready no longer closes the patch wizard; it now stays open on the plugin page.
- Two plugins that would mix up each other's files, such as two copies of the same plugin, can no longer be used together. MPQDraft now says which ones they are.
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
- The command line version now shows its output and errors in the terminal it's started from. Before, they were only seen when sent to a file. Letters outside English in them are now readable.
- The SEMPQ wizard no longer refuses to save in folders such as Desktop or Documents when Windows has marked them read-only, which it does to folders with a custom look. It now tries making a file there instead.
- Old plugins are again only started in the game, as in 2009, and not also asked their name and number there, which some might not expect.
- A game whose own files use its MPQs while the game is closing no longer crashes then.
- Debug builds no longer write a garbled line to their log when MPQDraft is in a folder with a very long path.
- Debug builds now close and delete their log properly, and no longer crash on a very long log line or name.
- Applications remembered in the patch wizard under a name with a slash, such as "AC/DC", now come back under that name.
- MPQDraft's patcher and SEMPQs are a little smaller, as code they never used is left out.
- A supported game remembered in the patch wizard without an icon keeps the game's own icon. An application remembered under a name of its own and without an icon is listed without one, rather than with the icon for a missing file.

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
