/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/helpers/droppedfiles.h"
#include "app/gui/helpers/mpqfiles.h"
#include <QDir>
#include <QFileInfo>

DroppedFiles findDroppedFiles(const QStringList &arguments)
{
    DroppedFiles files;
    for (const QString &argument : arguments) {
        const QFileInfo info(argument);
        if (argument.isEmpty()) {
            continue;
        }
        if (info.isDir()) {
            files.folders << QDir::toNativeSeparators(QDir::cleanPath(info.absoluteFilePath()));
            continue;
        }
        if (!info.isFile()) {
            continue;
        }

        const QString path = QDir::toNativeSeparators(info.absoluteFilePath());
        if (isMPQFileName(path)) {
            files.mpqs << path;
        } else if (info.suffix().toLower() == "qdp") {
            files.plugins << path;
        }
    }
    return files;
}

QStringList utf8Arguments(int argc, char *argv[])
{
    QStringList arguments;
    for (int i = 1; i < argc && argv[i]; ++i) {
        arguments << QString::fromUtf8(argv[i]);
    }
    return arguments;
}
