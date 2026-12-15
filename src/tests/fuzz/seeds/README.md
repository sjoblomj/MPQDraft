# Seeds for the fuzz targets

One folder for each target that has seeds of its own, which `CMakeLists.txt`
names. Every file in a target's folder is one input it starts from. Some
targets also start from files elsewhere in the source, such as the test
plugins' descriptions and the GUI's icons.

The binary seeds were written with the code that writes them in MPQDraft, so
they're what MPQDraft makes:

- `peresources/everything.dll`: `makeTestPE` in `tests/testpe.h`, with the
  sample plugin's description, version information, stub data made by
  `packStubData`, and an icon group with its images in two languages.
  `empty.dll` is a DLL without resources, and `cut-off-in-resources.dll` one
  cut off where its resources' data is, though their directory is whole,
  which the fuzz job found was taken as having them.
- `stubdata/`: `packStubData`, for a SEMPQ that finds its game by the
  registry, and one that finds it by a folder. `shared-text.bin` was made by
  hand, after what the fuzz job found: its strings are all the same text, which
  counted for each is more than a stub has room for.
- `modulenames/names.txt`: `FormatModuleNames`, in code page 932, with a name
  whose letter has a backslash as its second byte.
- `gamereports/`: `formatGameReport` and `formatGameNote`.

An input that made a target fail belongs here too, under a name that says
what it was, so its test keeps checking it.
