/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// mpqfiles.h : The kinds of files that are MPQs: .mpq, and .d2m from the Diablo
// II Mod Manager

#ifndef MPQFILES_H
#define MPQFILES_H

#include <QString>
#include <QStringList>

// Whether the file's name has an MPQ extension, in any case
bool isMPQFileName(const QString &fileName);

// The full paths of the MPQ files in a folder, not its subfolders
QStringList mpqFilesInFolder(const QString &folder);

#endif // MPQFILES_H
