/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Files dropped on MPQDraft's exe, or given to it by a shortcut

#ifndef DROPPEDFILES_H
#define DROPPEDFILES_H

#include <QStringList>

struct DroppedFiles {
    QStringList mpqs;     // Full native paths of the MPQs (.mpq and .d2m files)
    QStringList plugins;  // Full native paths of the .qdp files
    QStringList folders;  // Full native paths of folders, for the MPQs in them

    bool isEmpty() const { return mpqs.isEmpty() && plugins.isEmpty() && folders.isEmpty(); }
};

// Picks the existing MPQs, .qdp files and folders out of the arguments, which
// don't include the program's name. Everything else is ignored.
DroppedFiles findDroppedFiles(const QStringList &arguments);

// The arguments after the program's name, from an argv in UTF-8, as MPQDraft's
// WinMain makes it. QApplication::arguments() would read it as the system code
// page once it isn't ASCII, as it differs from the C runtime's own.
QStringList utf8Arguments(int argc, char *argv[]);

#endif // DROPPEDFILES_H
