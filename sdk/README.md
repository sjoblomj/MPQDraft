# MPQDraft plugin SDK

A plugin is a DLL that MPQDraft loads into a game, along with a mod's MPQs, to change what MPQs alone can't. This SDK has what's needed to write one:

- **MPQDraftPlugin.h**: The plugin interface, for C and C++. Its comments are the reference for everything said here. In MPQDraft's own source, it's in **src/core**.
- **sample**: A small plugin to start from, which reports the files a game opens from its MPQs.
  - **sampleplugin.c**: The plugin.
  - **sampleplugin.ini**: Its description: its name, its settings, and their translations.
  - **sampleplugin.rc**: Puts the description in the DLL.
  - **build-mingw.sh**, **build-msvc.bat**: Build it.
  - **LICENSE.md**: The sample's license: MIT or CDDL, as you choose, so a plugin started from it can have any license.
- **LICENSE.md**: The CDDL, which is the license of MPQDraft and of the header. It covers the header alone, and not a plugin that includes it.

This guide is about new-style plugins, which export `GetMPQDraftPlugin2`. They need the version of MPQDraft the SDK came with, or a later one. The header also describes old-style plugins, which are C++ classes, and still work.

## Building the sample

A plugin has to be a 32-bit DLL, as the games are. It can be written in any language that can make one. The sample is plain C, and uses nothing but Windows. MPQDraftPlugin.h needs C99 or later, or C++ of any version.

With MinGW-w64, on Windows or Linux:
```
sh sample/build-mingw.sh
```
With Visual C++, from an "x86 Native Tools Command Prompt":
```
sample\build-msvc.bat
```
Either makes **SamplePlugin.qdp**. MPQDraft takes plugins named `.qdp` or `.dll`.

`GetMPQDraftPlugin2` is exported with `__declspec(dllexport)`. No `.def` file is needed: MPQDraft finds it under the names both compilers give it.

## Trying it

MPQDraft's command line is the quickest way to try a plugin, as it prints everything the plugin reports. Start a game with the plugin:
```
start /wait MPQDraft.exe patch --target "C:\Starcraft\StarCraft.exe" --plugin SamplePlugin.qdp
```
When the game has ended, MPQDraft prints each report on a line:
```
[info] File log (sample plugin): Logging the files the game opens, in: C:\Starcraft\StarCraft.exe
[info] File log (sample plugin): Opened: rez\gluAll.tbl
```
`start /wait` makes `cmd.exe` wait for MPQDraft, which it otherwise doesn't. The exit code is 0 if the game was patched, however soon it ended, and 1 if it couldn't be started or patched, or a plugin stopped it. The reason is printed as an `[error]` line, with what the plugins reported.

Options for trying plugins:

- `--plugin-option name=value` gives one of the plugin's settings, and can be given several times. With several plugins that have a setting by that name, write `id:name=value`, with the plugin's ID. A yes or no setting takes `yes` or `no`, and a choice the name of the choice:
  ```
  --plugin-option filter=unit --plugin-option log_mpqs=no --plugin-option limit=all
  ```
- `--plugin-log file.txt` also writes the reports to a file, which is there after the terminal is closed.
- `--wait-for-debugger` makes the game wait for a debugger; see below.
- `--mpq mod.mpq` adds a mod's MPQ, and `--plugin` can be given several times.

A game that starts itself again loads the plugins again in each of its processes. The reports then say which process they came from, as in `[info] File log (sample plugin) (process 2): ...`.

The plugin also appears in MPQDraft's wizards, once it's added to the plugin list there. Its settings are behind the Configure button.

To test the player's side, make a SEMPQ with the plugin and run it with the environment variable `MPQDRAFT_SEMPQ_MESSAGES` set to a file. The SEMPQ then writes each message it would show to that file, such as why a plugin refused the player's version of the game, instead of showing it, so nothing has to close the window. The file is emptied as the SEMPQ starts, and the exit code is 0 if the game was patched and 1 if not, as for `patch`:
```
set MPQDRAFT_SEMPQ_MESSAGES=C:\Tests\messages.txt
start /wait MyMod.exe
```

All of this works with Wine too.

## How a plugin is made up

### The description

Every plugin has a description: a short text that tells MPQDraft what the plugin is without running it. It's a resource of type `RCDATA` named `MPQDRAFT_PLUGIN`, which the `.rc` file makes from the `.ini` file. It has to say `id` and `name`:
```
id=com.example.myplugin
name=My plugin
```
The ID tells the plugin apart from all others, so choose your own, and keep it between versions. The description can also say which games the plugin is for and which version of MPQDraft it needs. See "PLUGIN DESCRIPTION" in the header.

### Settings

A plugin declares its settings in the description, and MPQDraft shows them, checks them, remembers them and passes them on, also in SEMPQs. A setting is a file to read, which MPQDraft packs into SEMPQs, a file to write, such as a log, a line of text, a yes or no, or a choice. The plugin never shows a window for them. See "PLUGIN SETTINGS" in the header, and `GetSetting` in the sample.

A setting that only matters with a certain value of another can be greyed out otherwise, with `enabled_if`:
```
[setting write_log]
type=bool
label=Write a log

[setting log_file]
type=output
label=Log file
enabled_if=write_log:yes
```
The plugin is then given the greyed setting's default, or no file, whatever the user had chosen, also if it's given with `--plugin-option`.

An image can be shown above the settings, such as a banner with the plugin's name. It's a PNG, which the `.rc` file adds beside the description. See "PLUGIN IMAGE" in the header.
```
MPQDRAFT_PLUGIN_IMAGE RCDATA "banner.png"
```

### Translations

The name, the description and the settings' texts can be given in more languages, as `name.sv=`. See "TRANSLATED DESCRIPTIONS" in the header. For its own messages, the plugin is told the user's language in `MPQDRAFTHOST2::szLanguage`.

### The functions

`GetMPQDraftPlugin2` gives MPQDraft an `MPQDRAFTPLUGIN2`: a structure of pointers to the plugin's functions. Only `InitializePlugin` is required, and the rest are left as `NULL` if the plugin doesn't have them.

A plugin runs in two places, which are separate processes, so nothing it keeps in memory in one is there in the other.

Outside the game, in MPQDraft or in a SEMPQ:

| Function | When | What for |
| --- | --- | --- |
| `CanPatchExecutable` | When the user picks plugins, and each time the game is about to start | Refusing a game or a version of it the plugin doesn't work with |
| `CheckReady` | When the user is about to start the game or make a SEMPQ. Not when a SEMPQ is run. | Checking the settings and what's selected, with errors and warnings |
| `GetModules` | Before the game starts or a SEMPQ is made | Naming the plugin's own data files, which MPQDraft packs into SEMPQs |
| `PrepareGame` | Each time the game is about to start, also from a SEMPQ | What has to be in place before the game runs |

In the game:

| Function | When | What for |
| --- | --- | --- |
| `InitializePlugin` | Before any of the game's own code has run | Reading the settings, hooking functions, changing the game |
| `OnMPQChange` | Each time an MPQ opens or closes, and before it closes | Waiting for one of the game's files, and letting go of one in time |
| `OnGameExit` | When the game exits normally | Saving and summing up |

"WHEN AND WHERE NEW-STYLE PLUGINS ARE CALLED" in the header says which thread each is called on, and what's allowed there.

### What MPQDraft does for the plugin in the game

`InitializePlugin` is given an `MPQDRAFTSERVER2`, which the plugin keeps, and can use from any thread until the game exits:

- What it's used with: the game, its version, the other plugins, and its own settings.
- `GetPluginModule` finds the plugin's data files.
- `GetOpenMPQs` and `ReadMPQFile` list the MPQs open in the game, and read a file from one of them.
- `Report` tells the user of an error, or logs a warning or other message.
- `HookFunction` has the game call a function of the plugin's in place of one a DLL exports, working together with MPQDraft's own hooks and other plugins'.
- `FindModule` finds a DLL by the name `HookFunction` takes, so `"Storm.dll"` finds the game's Storm whatever its file is called, for calling its functions.
- `nProcessDepth` and the members after it tell whether a launcher started the game, and whether the game has started itself again.

## Things to get right

- **Check `cbSize` before using what was added later.** Every structure starts with its size. A plugin that uses a member added after the first version checks that the structure it was given is large enough. The plugin's own structure says how much of it the plugin knows.
- **Text is UTF-8.** File names too. The game's own functions, such as Storm's, take the system code page, so a name from one is converted, through UTF-16 with `MultiByteToWideChar(CP_ACP, ...)` and `WideCharToMultiByte(CP_UTF8, ...)`, before it's reported or compared with a setting. The sample shows how. A text setting can hold letters the system code page lacks, unlike a file setting, which MPQDraft checks. A plugin that puts one beside the game's own text, such as in a file name or a format for a log of them, can warn about letters that don't convert in `CheckReady`, with `WideCharToMultiByte`'s `lpUsedDefaultChar`.
- **`InitializePlugin` mustn't wait for the game.** The game can't start until it returns. For later, use `OnMPQChange`, or hook a function the game calls then, such as `CreateWindowExA` or `ShowWindow`, with `HookFunction`.
- **A hook is called from any thread, until the process ends.** It can't be removed, and the plugin is never unloaded from the game. `OnGameExit` mustn't free what a hook uses. A log the plugin keeps is best flushed after each line rather than closed in `OnGameExit`, which also keeps it if the game crashes.
- **A hook mustn't wait for a thread that uses the server.** A hook on a function Storm calls, such as `CreateFileA`, may run while MPQDraft holds the lock it keeps the MPQs with, so waiting there for another thread in `ReadMPQFile` hangs the game. `GetProcAddress` can't be hooked; hook the function the game looks up instead.
- **To stop the game, report an error and return FALSE** from `InitializePlugin` or `PrepareGame`. MPQDraft shows the error, so the plugin needn't show a window of its own. The same goes for refusing a program in `CanPatchExecutable`, and for `GetModules`: they're given an `MPQDRAFTCALL2` to report why with. Say which versions the plugin is for, as "can't be used" alone doesn't tell the user what to do.
- **Don't keep files beside the plugin.** In a SEMPQ, the plugin and its data files are unpacked to a temporary folder, which is deleted when the game ends. What should be kept belongs under the user's application data folder.
- **A SEMPQ's player isn't its author.** `CheckReady` runs where the SEMPQ is made. What only the player's computer can tell, such as the game's version, is checked in `CanPatchExecutable`, `PrepareGame` or `InitializePlugin`.

## Debugging

A debugger can't start the game itself, as MPQDraft has to, and by the time one is attached, `InitializePlugin` has mostly returned. With `--wait-for-debugger`, the game waits until a debugger has attached, in each process the plugins are loaded in:
```
MPQDraft.exe patch --target "C:\Starcraft\StarCraft.exe" --plugin SamplePlugin.qdp --wait-for-debugger
```
Attach the debugger to the game's process. The game then stops in the debugger, in MPQDraft's own DLL, just before the plugins are loaded. The plugin's DLL isn't loaded in the game yet, so set breakpoints in it that take effect as it loads, and let the game run on. If no debugger is attached, the game has to be ended by hand, such as from Task Manager.

The functions called outside the game run in MPQDraft's own process, which a debugger can start as any other program.

If the plugin crashes in the game during one of MPQDraft's calls to it, MPQDraft ends the game and reports which plugin, which call and where. A crash in one of the plugin's hooks or threads is reported too, by where it happened, unless the game has its own crash handling. Each report names a crash log in the temporary folder, with the registers, the call stack and the memory around them.

## Working with older versions of MPQDraft

Versions of MPQDraft before the new-style interface only look for `GetMPQDraftPlugin`, and refuse a plugin that only has `GetMPQDraftPlugin2`. A plugin can export both, to work with either. This version then uses `GetMPQDraftPlugin2`.

Older versions find `GetMPQDraftPlugin` only under that plain name, while compilers give it a longer one, so it's exported with a `.def` file. `GetMPQDraftPlugin2` is left out of it, as the header's declaration exports it:
```
EXPORTS
    GetMPQDraftPlugin=GetMPQDraftPlugin@4
```
That's for MinGW. With Visual C++, the line is `GetMPQDraftPlugin` alone.

A plugin that needs something added in a later version of MPQDraft says so with `mpqdraft=` in its description, and older versions then refuse it with a message, without running it.
