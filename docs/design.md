# Design decisions

Decisions about how MPQDraft's code is put together, and why. Each one says what it asks of new code.

## The GUI is kept apart, so it can be replaced

MPQDraft's windows are one front end of several: the command line and SEMPQs use the same code without them. The GUI (`src/app/gui`) should stay a layer that could be swapped for another toolkit, or another Qt, without touching what's below it.

- **Nothing below the GUI knows of it.** `core`, `sempq`, `dll`, `common` and the command line don't include anything from `app/gui`, and don't use Qt. The GUI depends on them, never the other way round. Only the program's entry point, `app/MPQDraft.cpp`, which starts either the GUI or the command line, knows of both.
- **The GUI holds no logic of its own.** It turns what the user chose into `core`'s structures (`PatchTarget`, `GameLaunch`, `SEMPQCreationParams`, a plugin selection), and turns what comes back (`CoreMessage`, `GameReport`) into text and widgets. A rule that decides something, such as which plugins can be used together, how a patch is started, or whether a path can be used, belongs in `core` or `sempq`, where the command line has it too and a test can reach it without a window. When logic is found in a page, it's moved down as the page is next changed. What only the windows need, such as which plugins are listed and ticked (`helpers/pluginselection.h`), is in a helper without widgets, which a test can reach too.
- **The GUI doesn't talk to the system.** No `windows.h`, nothing from `common`: what it needs, such as the debug log or the length of text in the system code page, it gets from `core`.
- **Text crosses the boundary as UTF-8 or as `CoreMessage`.** The GUI translates `CoreMessage` codes itself (`helpers/coremessagetext.cpp`), so `core`'s messages can be shown in any language without `core` knowing of Qt's translations.
- **What the GUI remembers is its own** (`helpers/appsettings.h`). Nothing below it reads those settings.

A new front end would need `core`, `sempq` and `app/EmbeddedBinaries.h`, and nothing from the current GUI.

This isn't about following any particular version of Qt. MPQDraft is built with Qt 5, and the code compiles with Qt 6 too, but Qt 6's idioms aren't a goal.

## As much as can be is cross-platform

MPQDraft is a Windows program: it patches Windows games, from inside their processes. But most of its code is plain C++ and Qt, and is built and tested on Linux as well as Windows, so that it stays that way. A native build is quick to work in, catches what the cross-compiler doesn't, and keeps the parts that need Windows small and visible.

**Only for Windows**, by their nature:

- `src/dll`: the patcher, which runs in the game
- `src/common`: hooking, injection, resources and the debug log
- `src/sempq/stub`: the SEMPQ's own program
- `src/app/MPQDraft.cpp`, `app/cli/main_cli.cpp`, `app/cli/Console.cpp` and `app/cli/MPQDraftCLI.cpp`: the program's entry point, and running the command line's commands in the terminal it was started from, with Windows' console and its wide command line. Parsing the command line (`CommandParser`, `AnsiArgs`) is built everywhere.
- the `_win.cpp` files below

**Everything else** is built on every system: `core`, `sempq`, the GUI and the command line's parsing, with their tests. CI builds and tests them on Linux as well as Windows (`.github/workflows/linux-build.yml`).

Where code that's built everywhere needs something only Windows has, it goes through an interface whose Windows half is in a file of its own:

| Interface | Windows | Elsewhere |
|---|---|---|
| `core/System.h`: files, the registry, DLLs and their resources, programs' versions and icons, errors, the user's language, the debug log | `core/System_win.cpp` | `core/System_other.cpp`, which reads resources and versions from the files themselves with `core/PEResources.h` |
| `core/TextEncoding.h`: text in the system code page | `core/TextEncoding_win.cpp` | `core/TextEncoding_other.cpp` |
| `sempq/SEMPQCreator.h`: writing SEMPQs, which needs Windows' functions for writing resources, to give the stub its icon | `sempq/SEMPQCreator_win.cpp` | `sempq/SEMPQCreator_other.cpp` |
| `app/EmbeddedBinaries.h`: the patcher DLL and the stub that the program carries | `app/EmbeddedBinaries_win.cpp` | `app/EmbeddedBinaries_other.cpp` |

CMake picks one of each (`MPQDRAFT_SYSTEM` in `src/CMakeLists.txt`). What it asks of new code:

- **No `#ifdef _WIN32` in code that's built everywhere.** A function that needs Windows goes in one of the interfaces above, or a new one like them, with both halves. The one exception is `core/MPQDraftPlugin.h`, the plugin interface, which plugin authors compile as it is, and which has the only stand-ins for Windows' types (`DWORD`, `BOOL`, `HWND` and the like). MPQDraft's own headers that need those types get them from it.
- **The other half does what it can.** Files and folders work everywhere, with the standard library, and so does reading a program's or DLL's resources and version from its file. What only Windows has fails as it would on Windows when something's missing: there's no registry value, and a DLL's code can't be loaded. So a new-style plugin is listed from its description, but can't be used; an old-style plugin isn't added; a game isn't started and a SEMPQ isn't made, each saying why the way it does on Windows, and nothing above the interface needs to know which system it's on.
- **Where both halves do the same thing, the tests check that they agree.** `PEResources.h` reads what Windows' own functions read on Windows, and the tests read the same files both ways there.
- **Windows' path rules stay Windows' own.** Whether a path is a full one, and resolving `..`, is asked of the system (`isRelativePath`, `canonicalPath`), so on Windows they're exactly what Windows does. Paths the game is given are always Windows paths, and only made on Windows.
- **Tests that are the same everywhere run everywhere.** They're in the first part of `src/tests/CMakeLists.txt`. A test that needs what only Windows has, such as a code page's tables, checks for it and skips itself, rather than being left out with `#ifdef`. A plugin that only needs to be listed can be made by the test itself, on any system (`src/tests/testpe.h`). The rest of the tests, which run the patcher, plugins and games, are only built for Windows.

Running the patcher anywhere but on Windows isn't a goal; Wine is how MPQDraft runs on Linux.
