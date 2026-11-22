@echo off
rem SPDX-License-Identifier: MIT OR CDDL-1.0
rem Builds the sample plugin with Visual C++. Run it from an "x86 Native Tools
rem Command Prompt", as the plugin has to be 32-bit, as the games are.
setlocal
cd /d "%~dp0"

rem MPQDraftPlugin.h is one folder up in the SDK, and in src\core in MPQDraft's own source
set INCLUDE_DIR=..
if not exist "%INCLUDE_DIR%\MPQDraftPlugin.h" set INCLUDE_DIR=..\..\src\core

rem The description, sampleplugin.ini, goes into the DLL as a resource
rc /nologo /fo sampleplugin.res sampleplugin.rc || exit /b 1
cl /nologo /O2 /W3 /LD /I"%INCLUDE_DIR%" sampleplugin.c sampleplugin.res /Fe:SamplePlugin.qdp /link user32.lib || exit /b 1
del sampleplugin.res sampleplugin.obj SamplePlugin.lib SamplePlugin.exp 2>nul
echo Built SamplePlugin.qdp
