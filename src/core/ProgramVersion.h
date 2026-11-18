/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// ProgramVersion.h : Reads a program's version from its version information.

#ifndef PROGRAMVERSION_H
#define PROGRAMVERSION_H

#include <string>

// A program's version from its version information, such as "1.16.1.1", or an
// empty string if it has none. The path is in the system code page. Always
// empty on other systems than Windows.
std::string getProgramVersion(const std::string &path);

#endif // PROGRAMVERSION_H
