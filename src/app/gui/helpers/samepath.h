/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// samepath.h - Whether two paths name the same file
//
// Qt's file dialogs give paths with forward slashes, while dropped files and
// the command line give backslashes. Windows also ignores case in paths. The
// paths are compared as Windows does on every system, so that the GUI behaves
// the same when built on Linux, where Qt leaves backslashes as they are.

#ifndef SAMEPATH_H
#define SAMEPATH_H

#include <QDir>
#include <QString>

inline bool isSamePath(const QString &a, const QString &b)
{
    const auto cleaned = [](const QString &path) {
        return QDir::cleanPath(QDir::fromNativeSeparators(path).replace('\\', '/'));
    };
    return cleaned(a).compare(cleaned(b), Qt::CaseInsensitive) == 0;
}

#endif // SAMEPATH_H
