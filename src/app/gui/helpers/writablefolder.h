/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// writablefolder.h - Whether files can be made in a folder

#ifndef WRITABLEFOLDER_H
#define WRITABLEFOLDER_H

#include <QDir>
#include <QString>
#include <QTemporaryFile>

// Tries it, with a file that's removed again. Asking Qt isn't enough: unless
// NTFS permissions are looked up, it calls a folder unwritable when it has the
// read-only flag, which Windows sets on folders such as Desktop to mark them
// as customised, and which doesn't stop files being made in them.
inline bool canCreateFilesIn(const QString &folder)
{
    QTemporaryFile probe(QDir(folder).filePath(QStringLiteral("mpqdraft_XXXXXX.tmp")));
    return probe.open();
}

#endif // WRITABLEFOLDER_H
