# MPQDraft
MPQDraft allows in-memory patching of game data files, added features through plugins, and creation of self-executing mods.

This fork aims to modernise MPQDraft for use on Win10 APIs and streamline the development process.

MPQDraft supports two modes:
1. Patching games locally: You run the game you choose with the MPQs and plugins that you specify. This mode is for playing mods.
2. SEMPQ (Self-Executing MPQ) creation: You create an executable with your mod that you can distribute to others. All they need to do is to run the executable; they do not need to have MPQDraft installed. This mode is for mod creators, wishing to make it easy for others to run their mods.


## Supported games
There is built in-support for the following games. Other 32-bit games that use MPQs and Storm.dll should theoretically also work. A game with Storm built into its program, instead of a Storm.dll, can't be patched with MPQs, and MPQDraft says so instead of starting it.

- Diablo
- Diablo: Hellfire
- Diablo II (before version 1.14, which has no Storm.dll)
- Starcraft
- Starcraft Campaign Editor (StarEdit)
- Warcraft II: Battle.net Edition
- Warcraft III: Reign of Chaos
- Warcraft III: The Frozen Throne
- Warcraft III: World Editor
- Lords of Magic SE


## GUI
MPQDraft comes with a GUI written in Qt. To start it, simply run the MPQDraft executable. It runs in CLI mode when the first argument is a command (`patch`, `sempq` or `list-games`) or an option starting with `-`, such as `--help`. Other arguments, such as files dropped on the executable, open the GUI. Dropped MPQs (`.mpq`, or `.d2m` from the Diablo II Mod Manager) and plugins (`.qdp`) open the patch wizard with them already added and ticked.


## MPQs and plugins

### Which MPQ wins
When several MPQs have the same file, the game gets it from the one with the highest priority. A mod's MPQs always come before the game's own.
- In the wizards, MPQs higher up in the list have higher priority.
- On the command line, the last `--mpq` has the highest priority.
- A SEMPQ carries one MPQ.

Plugins are started in the order they're listed in, or given on the command line.

### Limits
Up to 64 MPQs and 32 plugins can be used at once, and the plugins can bring up to 256 files of their own between them. Before 2026, it was 8 MPQs, 8 plugins and 32 files.

### File names
The games and the old plugins can only open files whose paths fit Windows' language for non-Unicode programs (the system code page). So the paths of the game, the MPQs, the plugins and the files plugins use can only have letters of that language, such as Western European letters on an English or Swedish Windows, besides English letters. MPQDraft refuses other paths, in the wizards and on the command line, and says which.


## Command Line Usage

### Patch Command
To run a mod on the target you specify, use the `patch` command:

```
MPQDraft.exe patch --target <exePath> --mpq <mpqFile> --plugin <qdpFile>
```

Example:
```
MPQDraft.exe patch --target "C:\Starcraft\StarCraft.exe" --mpq "C:\Mod\my_mod_1.mpq" --mpq "C:\Mod\my_mod_2.mpq" --plugin "C:\Mod\my_plugin_1.qdp" --plugin "C:\Mod\my_plugin_2.qdp"
```

Diablo II and Warcraft III are started through a launcher. Give the launcher as the target, such as `Diablo II.exe`, `Warcraft III.exe` or `Frozen Throne.exe`: MPQDraft starts it, and patches the game it starts, `Game.exe` or `War3.exe` in the same folder. A SEMPQ for one does the same on the player's computer, whether or not the game was there when it was made, and patches the launcher itself where the game isn't beside it.

### SEMPQ Command

To create a SEMPQ (Self-Executing MPQ), use the `sempq` command. Three modes are available using the `sempq` command

- **Supported game mode**: Target one of the games that MPQDraft has built-in support for.
- **Custom registry mode**: The SEMPQ uses the Windows Registry to find the path of the game that will be launched on the end-users system. In case you want to target something that is not in the built list of supported games, you can use this mode to specify the target.
- **Custom target mode**: Here, a hard-coded path to an executable can be given. This requires the target application to be present on the end-users system under the exact given path.

#### Supported Game Mode

```
MPQDraft.exe sempq --output <sempqFile> --name <sempqName> --icon <iconFile> --mpq <mpqFile> --plugin <qdpFile> --game <game>
```

Example:
```
MPQDraft.exe sempq --output starwars_tc.exe --name "Star Wars TC" --icon starwars.ico --mpq sctc.mpq --plugin "C:\Mod\my_plugin_1.qdp" --game starcraft
```

For the `game` parameter, use `list-games` to see a list of supported games and their aliases (use any alias at your convenience to specify the game).

#### Custom Registry Mode

```
MPQDraft.exe sempq --output <sempqFile> --name <sempqName> --icon <iconFile> --mpq <mpqFile> --plugin <qdpFile> --reg-key <regKey> --reg-value <regValue> [--exe-file <exeFile>] [--target-file <targetFile>] [--full-path]
```

Example:
```
 MPQDraft.exe sempq --output starwars_tc.exe --name "Star Wars TC" --icon starwars.ico --mpq sctc.mpq --plugin "C:\Mod\my_plugin_1.qdp" --reg-key "SOFTWARE\Blizzard Entertainment\SomeGame" --reg-value "InstallPath" --exe-file "SomeGame.exe" --target-file "SomeGame.exe"
```

#### Custom Target Mode

```
MPQDraft.exe sempq --output <sempqFile> --name <sempqName> --icon <iconFile> --mpq <mpqFile> --plugin <qdpFile> --target <targetPath>
```

Example:
```
MPQDraft.exe sempq --output starwars_tc.exe --name "Star Wars TC" --icon starwars.ico --mpq sctc.mpq --plugin "C:\Mod\my_plugin_1.qdp" --target "C:\SomeGame.exe"
```

A relative `--target`, such as `SomeGame.exe` or `..\SomeGame\SomeGame.exe`, is taken from the folder the SEMPQ is in when it's run, so a SEMPQ to put in the game's folder can name the game alone.

The output file's name has to end in `.exe`, as Windows won't run it otherwise.

#### Replacing a file

If the output file already exists, a SEMPQ is replaced, so the same command can be run again after the mod has changed. Any other file is left alone, and the command fails, unless `--overwrite` is given. The file is only replaced once the new SEMPQ is complete. A SEMPQ is never saved over the MPQ, icon or plugin files it's made from.

### Output in the terminal
MPQDraft prints what it does, and any errors, in the terminal it was started from. As it's a windowed program, the terminal doesn't wait for it: the prompt comes back at once, and the output follows it. To have `cmd.exe` wait, and to get the exit code in `%ERRORLEVEL%`, start it with `start /wait`:
```
start /wait MPQDraft.exe patch --target "C:\Starcraft\StarCraft.exe" --mpq "C:\Mod\my_mod_1.mpq"
```
In PowerShell, `Start-Process -Wait -NoNewWindow MPQDraft.exe -ArgumentList ...` does the same. The output can also be sent to a file with `> output.txt`. The exit code is 0 if the command worked, and 1 if it didn't. For `patch`, it worked if the game was patched, however long it then ran, and if not, the reason is printed as an `[error]` line.

### Patching Options
Additional options can also be passed on:

- `--params`: Command-line parameters to pass to the target executable. These are passed directly to the game and have no effect on MPQDraft itself.
- `--extended-redir` / `--no-extended-redir`: Enable or disable extended file redirection (default: enabled, or for `sempq --game`, the game's own setting, which is off for Diablo II). Blizzard games use Storm.dll to access MPQ archives. Some Storm functions (like `SFileOpenFileEx`) can bypass the normal MPQ priority chain by accepting a specific archive handle. When enabled, MPQDraft hooks these functions to force them to search through the entire MPQ priority chain (including your custom MPQs), even when the game tries to read from a specific archive. Most Blizzard games including StarCraft and Warcraft III require this for mods to work correctly. Only disable if you experience compatibility issues.
- `--no-spawning`: Do not inject into child processes. By default, MPQDraft injects itself into any child processes created by the game, ensuring that patches work even if the game launches additional executables. Enable this flag if the game launches helper processes (updaters, launchers, crash reporters) that don't need patching and may cause issues. A game that restarts itself, such as Hellfire or Diablo 1.09, is still patched. It can't be used with a shunt count, as the game is then patched as soon as it starts.
- `--plugin-log <file>`: For plugin authors, with the `patch` command only. What the plugins report before the game starts and in the game is printed when the game has ended, and with this option also written to the file, in UTF-8, replacing what the file had. Each report is a line such as `[warning] My plugin: Old version`. If the game started itself again, each report from the game names the process it came from, as in `[warning] My plugin (process 2): Old version`.
- `--wait-for-debugger`: For plugin authors, with the `patch` command only. In each process the plugins are loaded in, the game waits for a debugger to attach before it loads them, for as long as it takes, and then stops in the debugger, on the thread that's about to load the plugins. Nothing of the plugins has run in the game by then, so breakpoints can be set in a plugin from its very start. Without plugins, the game doesn't wait. If no debugger is attached, the game has to be ended by hand, such as from Task Manager.
- `--debug-log <folder>`: Writes MPQDraft's debug log to the folder, and the log of each of the game's processes, for whoever helps with a game that won't patch. The same as setting `MPQDRAFT_DEBUG_LOG` (see below).
- `--shunt-count`: The number of times the game restarts itself before MPQDraft activates patching (default: 0, or with `--game`, that game's own count). Use 0 for most games: every copy of the game that's started is then patched, so it also works for games that restart themselves. Some games, such as Hellfire and Diablo 1.09, restart themselves once as soon as they're started. With 1, only the restarted game is patched, and not the short-lived first one. If the game doesn't restart itself, as Diablo 1.00 doesn't, nothing is patched with 1. It can't be used with `--no-spawning`.


### The debug log
When a game won't patch, the debug log says what MPQDraft did, step by step, which is what to send whoever helps. It's off unless the environment variable `MPQDRAFT_DEBUG_LOG` is set: to a folder, where the logs are written, or to anything else, such as `1`, for the temporary folder. It works for MPQDraft, its command line and SEMPQs alike, and the game's processes write logs of their own there too, named `MPQDraft Patcher log - <date and time> - <process ID>.txt`. For example, in a Command Prompt:

```
set MPQDRAFT_DEBUG_LOG=C:\Logs
MPQDraft.exe
```

What the user is told, such as why a patch failed, is shown as always; the log is for developers.

For plugin authors' tests, `MPQDRAFT_SEMPQ_MESSAGES` set to a file makes a SEMPQ write each message it would show to that file instead, in UTF-8, with an empty line after each. The file is emptied as the SEMPQ starts. Whether the game was patched is in the SEMPQ's exit code, 0 or 1.

### CLI Plugin Configuration
New-style plugins declare their settings, which are given with `--plugin-option name=value`, once for each setting. With several plugins that have a setting by that name, write `id:name=value`, with the plugin's ID. A yes or no setting takes `yes` or `no`, a choice the name of the choice, and a file its path.

Old-style plugins can have configuration dialogs instead. The CLI contains no support for those, but if one first runs MPQDraft in GUI mode, the plugins can be configured there, and those changes should persist when running in CLI mode.

### Writing plugins
The **sdk** folder is the plugin SDK: a guide, and a sample plugin in C with its build scripts. Each release also has it as a zip, together with the plugin interface, **src/core/MPQDraftPlugin.h**.


## Development

How the code is put together, and why, is in **docs/design.md**: the GUI is kept apart from the rest so it can be replaced, and everything that doesn't need Windows is built and tested on Linux too.

### Building in Visual Studio
- Open src\CMakeLists.txt in Visual Studio
- Build->Build Solution

### Building with GitHub Actions
The .github/workflows/windows-build.yml file contains a build pipeline that will produce an executable. Clone the repo and push on any branch to have the build automatically run. It builds with MXE (see below) on Linux, and runs the tests on Windows.

A second pipeline, .github/workflows/linux-build.yml, builds everything that doesn't need Windows natively on Linux, with Ubuntu's Qt 5, and runs its tests. The Windows pipeline runs it, and a release waits for it.

The build runs in a container image with MXE and Qt already built, described by **tools/mxe/Dockerfile**. Building Qt takes hours, so the image is built separately by .github/workflows/mxe-image.yml, which runs whenever the Dockerfile changes. The image is published to the GitHub container registry, tagged with a hash of the Dockerfile. After changing the Dockerfile, wait for that workflow to finish before the build pipeline can run. The same image can be used to build locally; see the comment at the top of the Dockerfile.

### Versions and warnings
A build's version is the date CMake was configured on, which names the exe, such as `MPQDraft-2026-11-27.exe`. A release is built as the version its tag names, with `-DMPQDRAFT_RELEASE_VERSION=2026-11-27`, as GitHub Actions does for a tag. A tag can have a suffix after its date, such as `2026-12-01-beta`, which names the exe but not Windows' version numbers, and is published as a pre-release. With `-DMPQDRAFT_WARNINGS_AS_ERRORS=ON`, as in GitHub Actions, a compiler warning fails the build.

### Building under Linux

MPQDraft can be cross-compiled for 32-bit Windows from Linux using MinGW-w64.

#### Prerequisites

Install the MinGW-w64 toolchain.

Debian / Ubuntu:

```bash
sudo apt install mingw-w64 g++-mingw-w64-i686-posix
```

Arch:
```bash
sudo pacman -S mingw-w64-gcc
```

#### Building without Qt (no GUI)

To build without the GUI, which needs Qt:

```bash
./tools/build-mingw32.sh
```

Output files will be in `build-mingw32/`:
- `MPQDraftDLL.dll` - The injection DLL
- `MPQStub.exe` - The SEMPQ stub executable
- `MPQDraft-<date>.exe` - MPQDraft with only its command line, which says so if it's started without a command

The same happens with `-DBUILD_GUI=OFF` in any build. The tests need Qt, so they aren't built then.

#### Building with Qt GUI (using MXE)

To build the full application including the Qt GUI, you need Qt5 compiled for MinGW. The recommended approach is to use [MXE (M Cross Environment)](https://mxe.cc/).

MPQDraft has to be a 32-bit program, as it loads the patcher DLL and the plugins into itself, and Qt 6 doesn't support 32-bit Windows, so it's built with Qt 5 even where Qt 6 is installed too. The code also compiles with Qt 6, for a 64-bit program built from it; `-DMPQDRAFT_QT_VERSION=6` picks it, though nothing tests that build.

1. **Install MXE dependencies**
(Ubuntu/Debian):

```bash
sudo apt install autoconf automake autopoint bash bison bzip2 flex \
    g++ g++-multilib gettext git gperf intltool libc6-dev-i386 \
    libgdk-pixbuf2.0-dev libltdl-dev libgl-dev libpcre3-dev libssl-dev \
    libtool-bin libxml-parser-perl lzip make openssl p7zip-full patch \
    perl python3 python3-mako python3-packaging python-is-python3 ruby \
    sed unzip wget xz-utils
```

Arch:
```bash
sudo pacman -S autoconf automake gettext git gperf intltool libtool \
    libxml2 make openssl patch perl python python-mako \
    python-packaging ruby sed unzip wget xz p7zip bison flex \
    glib2-devel bzip2 lzip bash
```

2. **Clone and build MXE with Qt5** (this takes 1-2 hours):

```bash
sudo git clone https://github.com/mxe/mxe.git /opt/mxe
sudo make -C /opt/mxe MXE_TARGETS='i686-w64-mingw32.static' qt5
```

If this fails, it could be because your compiler is too new. Try running this, and then the `make` command above again:

```bash
sudo sed -i '/--enable-libstdcxx-time \\$/a\
          CXXFLAGS='"'"'-g -O2 -std=gnu++11'"'"' \\' /opt/mxe/src/gcc.mk
```

3. **Build MPQDraft with Qt**:

```bash
MXE_ROOT=/opt/mxe ./tools/build-mingw32.sh
```

The resulting executables will be statically linked and won't require Qt DLLs to be distributed alongside the application.

#### Alternative: Using a custom Qt installation

If you have Qt for MinGW installed elsewhere (e.g., from the Qt installer), you can specify its path:

```bash
QT_MINGW32_PREFIX=/path/to/Qt/5.15.2/mingw81_32 ./tools/build-mingw32.sh
```

Note: This may have compatibility issues if the Qt installation uses a different MinGW version than your system's.

### Building natively on Linux

Everything that doesn't need Windows can also be built for Linux itself: the core, the GUI and their tests. The GUI then runs, for working on its pages, but can't patch a game or make a SEMPQ, and only lists new-style plugins, from their descriptions, without being able to use them. With Qt 5 installed (on Debian and Ubuntu, `qtbase5-dev libqt5svg5-dev qttools5-dev qttools5-dev-tools qttranslations5-l10n`):

```bash
cmake -S src -B build-native
cmake --build build-native --target all MPQDraftAllTests
QT_QPA_PLATFORM=offscreen ctest --test-dir build-native --output-on-failure
```

Where only Qt 6 is installed, add `-DMPQDRAFT_QT_VERSION=6`.

### Running the tests

The unit tests are in **src/tests**. They need Qt Test; those of the GUI are built along with it, and the rest also without it (`-DBUILD_GUI=OFF`). Those of code that's the same on every system are built in a native Linux build too; the others need Windows. New code should be written test-first.

```bash
ctest --test-dir <build directory> -C Release --output-on-failure
```

Cross-compiled builds run the tests with Wine. Under Wine, the test programs' messages may not appear, though the result is still correct. To read them, run a test program directly and write them to a file:

```bash
wine <build directory>/tests/PathTests.exe -o result.txt,txt
```

CI runs them on Windows, where there's no build tree, with `ctest --test-dir ci` in a copy of the tests folder: CMake writes **ci/CTestTestfile.cmake** beside them from the same list, with the same timeouts and paths relative to the folder, and each test is judged by the same **RunTest.cmake**. Setting `MPQDRAFT_TEST_EMULATOR=wine` runs that copy with Wine.

The kernel tests, **Kernel*Tests**, one for each part of the patcher, run the code that goes into a game's process, by starting a dummy game with a fake `Storm.dll` through the real patcher (see **src/tests/kernel**). If a game gets stuck, most likely on an error dialog, the test kills it after a timeout. Several check how long a game took, so ctest doesn't run two of them at once. A test that expects this shows the dialog for a few seconds if you run the tests on your desktop.

The readers of files from elsewhere, such as plugins' DLLs, icons and SEMPQs' stub data, have fuzz targets in **src/tests/fuzz**, built in native builds, with or without Qt. Each is a test, **Fuzz***, that runs its seeds and a fixed set of changed copies of them; with Clang and `-DMPQDRAFT_FUZZ=ON` they're built for libFuzzer, which CI's `fuzz` job runs for a few minutes each. Its **CMakeLists.txt** says how to fuzz with them.

Some of the tests depend on the system code page, so it's worth running them under several. Wine takes the code page from the locale, for example `LC_ALL=ja_JP.UTF-8` for code page 932. The locale has to be installed for this to work, or Wine misreads non-ASCII file names.


## Structure

- **docs**: Design decisions.
- **tools**: Build tools and scripts.
- **src**: Source code
  - **app**: The user-facing parts of MPQDraft.
    - **cli**: Command-line interface
    - **gui**: Graphical user interface
  - **common**: Windows helpers: hooking, injection, resources and the debug log
  - **core**: Core functionality, including plugin management and game detection. What it asks of the system is in **core/System.h**.
  - **dll**: The MPQDraft patcher DLL. The DLL is the heart of MPQDraft, and does all the work inside the process being patched, including the patching itself. **dll/GameState.h** lists its files by job.
  - **sempq**: Self-Executing MPQ (SEMPQ) creation logic.
    - **stub**: This is the SEMPQ stub code which launches the target process and initiates patching (though the patching itself is performed by the patcher DLL).
  - **tests**: Unit tests.


## Translations

The GUI has translations under `src/app/gui/translations`. Feel free to add your own or to improve translations by submitting Pull Requests!

### Using a translation

Translations are embedded into the executable at build time, so no extra files need to be shipped alongside it. Click the globe/language button on the main window to pick a language from the menu; the choice is remembered for next launch. On first launch, MPQDraft picks a language automatically based on your system locale, falling back to English if no matching translation is available.

### Updating a translation

If you change the source strings in the code, you need to run `lupdate` for each translation: `lupdate src/app/gui -ts src/app/gui/translations/mpqdraft_sv.ts -no-obsolete`

If you update the translations themselves but not the source strings in the code, you just build the program with `cmake --build build` -- this automatically updates the translation files.

The tests fail if a text isn't translated in every language, or if two buttons or tabs on a wizard's page have the same shortcut key (the letter after `&`) in some language.


## Credits and License
- [Justin Olbrantz (Quantam), creator of MPQDraft](http://qstuff.blogspot.com/2010/01/bibliography-programming.html).
- [milestone-dev, for adding CLI and doing a little modernising](https://github.com/milestone-dev/MPQDraft)
- [Johan Sjöblom (Ojan), for new GUI, major modernisation and refactoring, and cross-compilation support](https://github.com/sjoblomj/MPQDraft)

### Application
MPQDraft is licensed under CDDL. The sample plugin in **sdk/sample** is licensed under MIT or CDDL, as you choose, so a plugin started from it can have any license.

### Third-party code

- The CLI uses [CLI11](https://github.com/CLIUtils/CLI11) (**src/third_party/CLI11/CLI11.hpp**) for command line parsing. CLI11 is licensed under BSD-3-Clause.
- The GUI uses [Qt 5](https://www.qt.io/), licensed under the [LGPL version 3](https://www.gnu.org/licenses/lgpl-3.0.html). Releases link Qt statically. To use MPQDraft with a different or modified version of Qt, build MPQDraft from this source code against that Qt, as described under [Development](#development).

### Graphics and icons

- **src/app/gui/resources/images**: These were created by Joel Steudler for use in MPQDraft. Not for commercial use.
- **src/app/gui/resources/icons/blizzard**: These are from the games they represent, and owned by Blizzard Entertainment. Not for commercial use.
- **src/app/gui/resources/icons/sierra**: These are from the games they represent, and owned by Sierra Entertainment. Not for commercial use.
- **src/app/gui/resources/icons/StarDraft.{png,ico}**: This was taken from StarDraft, a predecessor of MPQDraft, written by separate authors, where it was used as the icon for Self-Executing CWADs (a precursor to Self-Executing MPQs). To be honest, it is unclear where this icon originated from, or who created it. Best not used commercially.
- **src/app/gui/resources/icons/***: Public domain icons.
