/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2007 Justin Olbrantz. All Rights Reserved.
*/

#ifndef QRESOURCE_H
#define QRESOURCE_H

#include <windows.h>

typedef HANDLE EFSHANDLEFORWRITE;
typedef HANDLE EFSHANDLEFORREAD;

// Call before anything else here
void WINAPI QResourceInitialize();

// Call before the program ends, after DeleteTemporaryFiles, which it doesn't do
void WINAPI QResourceDestroy();

// Deletes everything that ExtractTempResource and ExtractTempEFSFile have extracted
BOOL WINAPI DeleteTemporaryFiles();

// The folder this run unpacks its temporary files into, made on first use: a folder of its own in an MPQDraft folder in the Windows temporary folder. Beside it is a lock file of the same name with ".tmp" added, which is held open until DeleteTemporaryFiles, or until the process ends, so that DeleteLeftoverTemporaryFiles in another process leaves the folder alone meanwhile. lpszFolder receives the path without a final backslash, and must have room for MAX_PATH + 1 characters.
BOOL WINAPI GetTemporaryFolder(OUT LPSTR lpszFolder);

// Deletes what runs that have ended left in the MPQDraft folder in the Windows temporary folder, such as a patcher DLL that a program the game started still had loaded as they ended. Runs still going, this one included, are left alone. A file still in use stays, to be tried again next time.
void WINAPI DeleteLeftoverTemporaryFiles();

// Finds a resource in a module that's loaded, or in this process's EXE if hModule is NULL. The data needn't be freed, but goes when the module is unloaded.
BOOL WINAPI LookupResource(
	IN OPTIONAL HMODULE hModule, 
	IN LPCSTR lpszResourceName, 
	IN LPCSTR lpszResoureType, 
	OUT LPCVOID *lplpvResourceData, 
	OUT LPDWORD lpnResourceSize
);

// Writes a resource to a file, replacing any that's there

BOOL WINAPI ExtractResource(
	IN OPTIONAL HMODULE hModule,
	IN LPCSTR lpszResourceName, 
	IN LPCSTR lpszResourceType, 
	IN LPCSTR lpszFileName
);

// Writes a resource to a temporary file, whose path lpszOutFileName receives, until DeleteTemporaryFiles
BOOL WINAPI ExtractTempResource(
	IN OPTIONAL HMODULE hModule,
	IN LPCSTR lpszResourceName, 
	IN LPCSTR lpszResourceType, 
	// At least MAX_PATH characters
	OUT LPSTR lpszOutFileName
);

// Maps a whole file into memory, until UnmapViewOfFile. Fails if it can't be opened, or if there isn't enough free address space for it.
BOOL WINAPI MapFileIntoMemoryForRead(
	IN LPCSTR lpszFileName,
	OUT LPCVOID *lplpvFileData,
	OUT LPDWORD lpnFileSize
);

/*
	The Embedded File System (EFS) is a minimal archive format for a SEMPQ's plugins and their files, which are added to the stub after it's been linked, when its resources are troublesome to change.
	Files are stored end to end, uncompressed and unencrypted, by two numbers: a component ID, which is the plugin's, and a file ID.
*/

// Opens an EFS file to add files to it, and adds an empty one to the file on disk first. The handle can't be used to read. Returns NULL on failure.
EFSHANDLEFORWRITE WINAPI OpenEFSFileForWrite(
	IN LPCSTR lpszFileName, 
	// Must be 0
	DWORD dwUnused
);

// If it returns FALSE, the file has been closed, but is probably damaged, and should be deleted
BOOL WINAPI CloseEFSFileForWrite(
	EFSHANDLEFORWRITE hEFSFile
);

// Adds a file. The caller has to make sure that no other has the same two IDs, as it isn't checked.
BOOL WINAPI AddToEFSFile(
	IN EFSHANDLEFORWRITE hEFSFile,
	IN LPCSTR lpszFileName,
	IN DWORD dwComponentID,
	IN DWORD dwFileID,
	// A value kept with the file
	IN DWORD dwData,
	// Must be 0
	IN DWORD dwFlags
);

// Finds the EFS file in a file on disk, and gives the offset just after its end. Mapping the file up to there is enough for GetEFSHandleFromMappedFile, so whatever follows, such as a SEMPQ's MPQ, needn't be mapped. Returns FALSE if there is none.
BOOL WINAPI FindEFSArchiveEnd(
	IN HANDLE hFile,
	OUT LPDWORD lpdwEnd
);

// Finds the EFS file in a file that's mapped into memory, from its start. The handle needn't be closed, but is only valid while the file is mapped. Returns NULL if there's no EFS file, or it's damaged.
EFSHANDLEFORREAD WINAPI GetEFSHandleFromMappedFile(
	IN const BYTE *lpbyFileData, 
	IN DWORD dwFileSize
);

// Finds a file in the EFS file. The data needn't be freed, but goes when the EFS file is unmapped.
BOOL WINAPI LookupEFSFile(
	IN EFSHANDLEFORREAD hEFSFile,
	IN DWORD dwComponentID,
	IN DWORD dwFileID,
	OUT LPCVOID *lplpvFileData,
	OUT LPDWORD lpdwFileSize,
	// The value kept with the file
	OUT OPTIONAL LPDWORD lpdwFileData
);

// Writes a file in the EFS file to disk, replacing any that's there
BOOL WINAPI ExtractEFSFile(
	IN EFSHANDLEFORREAD hEFSFile,
	IN DWORD dwComponentID,
	IN DWORD dwFileID,
	IN LPCSTR lpszFileName
);

// Writes a file in the EFS file to a temporary file, whose path lpszOutFileName receives, until DeleteTemporaryFiles
BOOL WINAPI ExtractTempEFSFile(
	IN EFSHANDLEFORREAD hEFSFile,
	IN DWORD dwComponentID,
	IN DWORD dwFileID,
	OUT LPSTR lpszOutFileName
);

DWORD WINAPI GetNumEFSFiles(
	IN EFSHANDLEFORREAD hEFSFile
);

// Describes a file in the EFS file, by its number from 0 to GetNumEFSFiles - 1
BOOL WINAPI EnumEFSFiles(
	IN EFSHANDLEFORREAD hEFSFile,
	IN DWORD dwEFSFileIndex,
	OUT LPDWORD lpdwComponentID,
	OUT LPDWORD lpdwFileID,
	OUT OPTIONAL LPDWORD lpdwData,
	OUT OPTIONAL LPDWORD lpdwFileSize
);

#endif