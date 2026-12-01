/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// What the patcher DLL exports for starting a patched game, which MPQDraft,
// its command line and SEMPQs load the DLL for. They do it through
// core/GameLauncher.h rather than with these directly.
//
// This isn't a public interface: the DLL is always the one embedded in the same
// MPQDraft.exe, or packed into a SEMPQ by it, so the two always match, and the
// functions and the request can change freely between versions. A request of
// another size is refused.
#if !defined(PATCHERAPI_H)
#define PATCHERAPI_H

#include "core/MPQDraftPlugin.h"  // For Windows' types, also without Windows
#include "core/PatcherFlags.h"

// Everything a patch is started with. All text is in the system code page.
// A pointer that's optional may be NULL.
struct MPQDRAFTPATCHREQUEST
{
	DWORD cbSize;	// sizeof(MPQDRAFTPATCHREQUEST)

	// The program to start, and what it's started with after its own path, as
	// on a command line (optional: nothing)
	LPCSTR lpszProgramPath;
	LPCSTR lpszParameters;
	// The folder it's started in (optional: the program's own)
	LPCSTR lpszStartFolder;
	// The program the MPQs and plugins are for, which the one started may
	// start in turn, such as a game its launcher starts (optional: the same).
	// MPQDraft is put in every process of the game, but only this program's
	// get the MPQs and plugins.
	LPCSTR lpszTargetPath;

	DWORD dwFlags;		// MPQD_*
	// How many times the target is started before the one that's patched
	// (see PATCHTARGETEX)
	DWORD nShuntCount;

	// The MPQs, of which later ones have the higher priority
	DWORD nMPQs;
	const LPCSTR *lplpszMPQs;
	// The plugins' files. Those marked to execute are loaded as plugins, in
	// order.
	DWORD nModules;
	const MPQDRAFTPLUGINMODULE *lpModules;

	// The language new-style plugins are told, as a language tag such as "sv"
	// (optional: the Windows display language)
	LPCSTR lpszLanguage;
	// The file that collects what's reported for the game; see GameReports.h
	// (optional: nothing is collected, and errors in the game are shown in a
	// window there)
	LPCSTR lpszReportFile;
	// The host the plugins that prepare the game get, in the calling process,
	// when the caller has them loaded already, so they don't get a second one.
	// It must stay valid until the start returns (optional: the DLL's own,
	// with the language above).
	const MPQDRAFTHOST2 *lpHost;
	// The folder the debug log is written to, in the game's processes as in the
	// one asking (optional: no log). See common/QDebug.h.
	LPCSTR lpszDebugLogFolder;
	// The shortest time, in milliseconds, a game has to run for to count as
	// patched when nothing in the report file says whether it was (optional:
	// 0 is two seconds). See "Why a patch fails" below.
	DWORD dwShortestRunMs;
};

// A game that MPQDraftPatchStart has started, for MPQDraftPatchWait. Each start
// has one of its own, so several games can run at once.
struct MPQDRAFTPATCHSESSION;

// What a patch came to, as the functions below return it
enum class PatchResult : DWORD
{
	Started,			// MPQDraftPatchStart only: the game is running, patched
	Patched,			// The game was patched, and has ended
	Failed,				// It couldn't be started or patched: see "Why a patch fails"
	StoppedByPlugin,	// A plugin stopped the game, and has told the user why itself, or reported it
	InvalidRequest		// The request can't be used, and nothing was started
};

// MPQDraftPatchStart, exported by the patcher DLL, does everything up to the
// game running, patched: it asks the plugins that prepare the game, on the
// calling thread, starts the game and puts MPQDraft in it, and returns without
// waiting for the game to end. It returns Started, with the session to give
// MPQDraftPatchWait in lplpSession, or why the game wasn't started, with
// lplpSession NULL.
typedef PatchResult (WINAPI *MPQDraftPatchStartPtr)(IN const MPQDRAFTPATCHREQUEST *lpRequest, OUT MPQDRAFTPATCHSESSION **lplpSession);

// MPQDraftPatchWait, exported by the patcher DLL, waits until the game and every
// process it started before it have ended, frees the session, and returns
// Patched, or why not. It calls no plugin, and can be called on another thread
// than the game was started on.
typedef PatchResult (WINAPI *MPQDraftPatchWaitPtr)(IN MPQDRAFTPATCHSESSION *lpSession);

// MPQDraftPatch, exported by the patcher DLL, is the two one after the other
typedef PatchResult (WINAPI *MPQDraftPatchPtr)(IN const MPQDRAFTPATCHREQUEST *lpRequest);

// Why a patch fails: when one returns Failed or InvalidRequest, the reason
// has been added to the request's report file, as an error without a plugin's
// name, unless the request is NULL or of another size, which leaves nowhere to
// add it. With a report file, the game counts as patched if the process
// the MPQs and plugins are for got them loaded, however soon it ended. Without
// one, errors in the game are shown in a window there, and the game counts as
// patched if it ran for as long as the request's dwShortestRunMs, as it also
// does if the game was started as the program to patch but left nothing at all
// in the file. Nothing is told by the thread's last error.

// Function pointer type for GetMPQDraftPlugin
typedef BOOL (WINAPI *GetMPQDraftPluginPtr)(OUT IMPQDraftPlugin **lppMPQDraftPlugin);

#endif
