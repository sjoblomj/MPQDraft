/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Function pointer types for dynamically loading the MPQDraft patcher DLL
#if !defined(PATCHERAPI_H)
#define PATCHERAPI_H

#ifdef _WIN32
#include <windows.h>
#else
// Stub types for non-Windows builds, the same size as Windows' own
#include <stdint.h>
typedef void* LPVOID;
typedef void* LPSECURITY_ATTRIBUTES;
typedef const char* LPCSTR;
typedef char* LPSTR;
typedef uint32_t DWORD;
typedef int32_t BOOL;

struct STARTUPINFO {
    DWORD cb;
    LPSTR lpReserved;
    LPSTR lpDesktop;
    LPSTR lpTitle;
    DWORD dwX;
    DWORD dwY;
    DWORD dwXSize;
    DWORD dwYSize;
    DWORD dwXCountChars;
    DWORD dwYCountChars;
    DWORD dwFillAttribute;
    DWORD dwFlags;
    unsigned short wShowWindow;
    unsigned short cbReserved2;
    unsigned char* lpReserved2;
    void* hStdInput;
    void* hStdOutput;
    void* hStdError;
};
typedef STARTUPINFO* LPSTARTUPINFO;

#define WINAPI
#define IN
#define OUT
#define OPTIONAL
#endif

#include "PatcherFlags.h"
#include "MPQDraftPlugin.h"

/* 
	* CreateAndPatchProcess *
	This is the function that interfaces the high level (the GUI or the SEMPQ)
    with the low level (the patcher system and patcher DLL). Specifically,
    this is the only portion of the patching kernel that is directly exposed
    to the GUI and SEMPQ; all the stuff below this is internal to the DLL.
    This function itself is in the DLL, and must be called through a pointer
    obtained with GetProcAddress.

    Creates the process according the specs provided in the NEWPROCESSINFO,
    then performs injection of the MPQDraft system, and returns output info
    to the caller in NEWPROCESSINFO. Any cleanup of the NEWPROCESSINFO
    (e.g. the handles in lpProcessInformation) must be done by the caller.
    If FALSE is returned, the patching was unsuccessful, and the process
    should be terminated.
*/

// Function pointer type for the patcher DLL
typedef BOOL (WINAPI *MPQDraftPatcherPtr)(
	// These first 10 parameters are nothing other than the parameters passed to CreateProcess, and used for just that.
	IN LPCSTR lpszApplicationName,
	IN OUT LPSTR lpszCommandLine,

	IN OPTIONAL LPSECURITY_ATTRIBUTES lpProcessAttributes,
	IN OPTIONAL LPSECURITY_ATTRIBUTES lpThreadAttributes,

	IN BOOL bInheritHandles,
	IN DWORD dwCreationFlags,
	IN OPTIONAL LPVOID lpszEnvironment,
	IN OPTIONAL LPCSTR lpszCurrentDirectory,

	IN LPSTARTUPINFO lpStartupInfo,
	// Patching flags, which indicate various options for the patching operation
	IN DWORD dwFlags,
	// The directory of the MPQDraft program or the SEMPQ
	IN LPCSTR lpszMPQDraftDir,
	// The path of the patch target. The DLL will be injected into all processes, but only this process will have the MPQs and plugins loaded.
	IN LPCSTR lpszTargetPath,
	// Number of times to execute the patch target before actually loading the MPQs and plugins (see PATCHTARGETEX)
	IN OPTIONAL DWORD nShuntCount,
	// The number of MPQs to load in the target process
	IN OPTIONAL DWORD nPatchMPQs,
	// The number of auxiliary modules for the patching operation. Any modules marked as executable will be loaded as plugins.
	IN OPTIONAL DWORD nAuxModules,
	// The list of MPQ paths, one for each MPQ to be loaded. Later entries have higher priority.
	IN OPTIONAL LPCSTR *lplpszMPQNames,
	// The list of auxiliary modules. Plugins will be loaded in order.
	IN OPTIONAL const MPQDRAFTPLUGINMODULE *lpAuxModules
);

// MPQDraftPatcherStart, exported by the patcher DLL, takes what MPQDraftPatcher
// does, and has its type. It does everything MPQDraftPatcher does up to the
// game running: it asks the plugins, starts the game and patches it, and then
// returns, without waiting for the game to end. The plugins are called on the
// thread that calls it. If it returns TRUE, MPQDraftPatcherWait must be called
// before another game is started.

// Function pointer type for MPQDraftPatcherWait, exported by the patcher DLL.
// After MPQDraftPatcherStart has returned TRUE, waits until the game and every
// process it started have ended, and returns what MPQDraftPatcher would have.
// It calls no plugin, and can be called on another thread than the game was
// started on. MPQDraftPatcher is the same as the two, one after the other.
//
// Why a patch fails: when MPQDraftPatcher, or either of the two, returns FALSE,
// the reason has been added to the file given to MPQDraftSetReportFile, as an
// error without a plugin's name, unless a plugin stopped the game, which then
// has told the user why itself, or reported it, and GetLastError gives
// ERROR_CANCELLED. With such a file, the game counts as patched if the process
// the MPQs and plugins are for got them loaded, however soon it ended. Without
// one, errors in the game are shown in a window there, and the game counts as
// patched if it ran for two seconds, as it also does if the game was started
// as the program to patch but left nothing at all in the file.
typedef BOOL (WINAPI *MPQDraftPatcherWaitPtr)();

// Function pointer type for MPQDraftSetLanguage, exported by the patcher DLL. Sets
// the language new-style plugins are told in the games MPQDraftPatcher starts, as
// a language tag such as "sv", or NULL for the Windows display language, as they
// get if it's never called. Returns FALSE if the language isn't a tag.
typedef BOOL (WINAPI *MPQDraftSetLanguagePtr)(IN LPCSTR lpszLanguage);

// Function pointer type for MPQDraftSetReportFile, exported by the patcher DLL.
// Names the file that collects what new-style plugins report with
// MPQDRAFTSERVER2::Report in the games MPQDraftPatcher starts, by its path in
// the system code page. See GameReports.h. NULL or an empty string, as if it's
// never called, means the reports aren't collected. Returns FALSE, changing
// nothing, if the path is too long.
typedef BOOL (WINAPI *MPQDraftSetReportFilePtr)(IN LPCSTR lpszReportFile);

// Function pointer type for MPQDraftSetHost, exported by the patcher DLL. Gives
// the MPQDRAFTHOST2 that MPQDraftPatcher passes to new-style plugins it loads
// in the calling process, for MPQDRAFTPLUGIN2::PrepareGame. A program that has
// the plugins loaded already gives the host they got then, so they don't get a
// second one. It must stay valid until this is called again. NULL, as if it's
// never called, has the patcher DLL use a host of its own, with the language
// given to MPQDraftSetLanguage.
typedef void (WINAPI *MPQDraftSetHostPtr)(IN OPTIONAL const MPQDRAFTHOST2 *lpHost);

// Function pointer type for GetMPQDraftPlugin
typedef BOOL (WINAPI *GetMPQDraftPluginPtr)(OUT IMPQDraftPlugin **lppMPQDraftPlugin);

#endif
