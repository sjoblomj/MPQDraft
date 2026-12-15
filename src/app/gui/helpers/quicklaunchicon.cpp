/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#ifdef _WIN32
#define NOMINMAX  // Otherwise windows.h's macros can clash with Qt's headers
#include <windows.h>
#include <shellapi.h>
#endif

#include "app/gui/helpers/quicklaunchicon.h"
#include <QDir>
#include <QFileIconProvider>
#include <QFileInfo>

QPixmap iconFileImage(const QString &path, int size)
{
    if (path.isEmpty() || !QFileInfo(path).isFile()) {
        return QPixmap();
    }
    return QIcon(path).pixmap(size, size);
}

// Null if the program has no icon, for which Windows would give the one it shows for any program
static QIcon programIcon(const QString &path)
{
#ifdef _WIN32
    const QString nativePath = QDir::toNativeSeparators(path);
    if (!path.isEmpty() && ExtractIconExW(reinterpret_cast<const wchar_t *>(nativePath.utf16()), -1, NULL, NULL, 0) > 0) {
        return QFileIconProvider().icon(QFileInfo(path));
    }
#else
    Q_UNUSED(path);
#endif
    return QIcon();
}

QIcon quickLaunchIcon(const AppSettings::QuickLaunch &launch)
{
    for (const QString &path : {launch.iconPath, launch.program.iconPath}) {
        if (!iconFileImage(path, 32).isNull()) {
            return QIcon(path);
        }
    }
    const QIcon icon = programIcon(launch.program.executablePath);
    return icon.isNull() ? QIcon(":/icons/StarDraft.png") : icon;
}
