/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// quicklaunchicon.h : The icon a quick launch is shown with

#ifndef QUICKLAUNCHICON_H
#define QUICKLAUNCHICON_H

#include <QIcon>
#include "app/gui/helpers/appsettings.h"

// The icon in the program's file, or null if it has none, for which the system
// would give the one it shows for any program
QIcon programIcon(const QString &path);

// The icon the user gave it, or else its game's, or else the one in its program's
// file, or else StarDraft's. One whose file is gone, or isn't an image, is
// passed over.
QIcon quickLaunchIcon(const AppSettings::QuickLaunch &launch);

#endif // QUICKLAUNCHICON_H
