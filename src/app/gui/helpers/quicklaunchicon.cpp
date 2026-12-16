/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/helpers/quicklaunchicon.h"
#include "app/gui/helpers/wizardwidgets.h"
#include "core/System.h"
#include <QDir>
#include <QFileIconProvider>
#include <QFileInfo>

// Null if the program has no icon, for which the system would give the one it shows for any program
static QIcon programIcon(const QString &path)
{
    return programHasIconUtf8(QDir::toNativeSeparators(path).toStdString()) ? QFileIconProvider().icon(QFileInfo(path)) : QIcon();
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
