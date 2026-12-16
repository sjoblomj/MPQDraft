/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

#include <windows.h>

#ifndef QINJECTDLL_H
#define QINJECTDLL_H

// The function to call in the target process. FALSE is a fatal error, and the loader ends the process.
typedef BOOL (WINAPI *LPPATCHERENTRYPOINT)(
	LPCVOID lpvData, 
	// Nothing outside this data is copied into the target process, so it shouldn't hold any pointers
	DWORD nDataSize
);

/*
	* InjectDLLIntoProcessV3 *
	Loads a DLL in the target process, and optionally calls a function in it on the target thread, with some data. The thread then goes on from where it was. If it fails, the target process is likely unstable, and should be ended.
	The thread must have been created suspended, as it's risky to suspend one in the middle of something for this. The DLL is then loaded after the program's own DLLs have been initialized, but before any of its code runs, so before it has set an unhandled exception filter.
*/

BOOL WINAPI InjectDLLIntoProcessV3(
	IN HANDLE hTargetProcess,
	// The thread that loads the DLL
	IN HANDLE hTargetThread,
	// The DLL's path, in ANSI. Only used without lpfnPatcher.
	IN OPTIONAL LPCSTR lpDLLFileName,
	// The function to call, in a DLL this process has loaded with LoadLibrary, or NULL
	IN OPTIONAL LPPATCHERENTRYPOINT lpfnPatcher,
	// What the function is given
	IN OPTIONAL LPCVOID lpPatcherData,
	IN OPTIONAL DWORD nPatcherDataLen
);

#endif