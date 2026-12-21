/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// BuiltInStorm.h : Finds programs that have Storm, Blizzard's library that reads
// MPQs, built in, instead of using it as a DLL

#ifndef BUILTINSTORM_H
#define BUILTINSTORM_H

#include <string>

// Whether the program has Storm built in, as Diablo II's Game.exe has from
// version 1.14, and doesn't use a Storm DLL. MPQDraft can only load MPQs through
// a Storm DLL. The path is in the system code page. False means that nothing is
// known: the game may use a Storm DLL, perhaps loaded by another of its DLLs, or
// no Storm at all, or the file couldn't be read.
bool hasBuiltInStorm(const std::string& programPath);

#endif // BUILTINSTORM_H
