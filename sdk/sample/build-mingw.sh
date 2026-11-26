#!/bin/sh
# SPDX-License-Identifier: MIT OR CDDL-1.0
# Builds the sample plugin with MinGW-w64, on Windows (such as in MSYS2) or
# on Linux. The plugin has to be 32-bit, as the games are, so this needs the
# i686 compiler.
set -e
cd "$(dirname "$0")"

CC=${CC:-i686-w64-mingw32-gcc}
WINDRES=${WINDRES:-i686-w64-mingw32-windres}

# MPQDraftPlugin.h is one folder up in the SDK, and in src/core in MPQDraft's own source
INCLUDE=..
[ -f "$INCLUDE/MPQDraftPlugin.h" ] || INCLUDE=../../src/core

# The description, sampleplugin.ini, goes into the DLL as a resource
"$WINDRES" sampleplugin.rc -O coff -o sampleplugin.res
"$CC" -O2 -Wall -shared -static-libgcc -I"$INCLUDE" -o SamplePlugin.qdp sampleplugin.c sampleplugin.res
rm -f sampleplugin.res
echo "Built SamplePlugin.qdp"
