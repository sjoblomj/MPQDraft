/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/helpers/mpqfiles.h"
#include <QDir>

static const char* const MPQ_EXTENSIONS[] = {".mpq", ".d2m"};

bool isMPQFileName(const QString &fileName)
{
    for (const char* extension : MPQ_EXTENSIONS) {
        if (fileName.endsWith(QLatin1String(extension), Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

QStringList mpqFilesInFolder(const QString &folder)
{
    const QDir dir(folder);
    QStringList result;
    for (const QString &fileName : dir.entryList(QDir::Files, QDir::Name | QDir::IgnoreCase)) {
        if (isMPQFileName(fileName)) {
            result << dir.absoluteFilePath(fileName);
        }
    }
    return result;
}
