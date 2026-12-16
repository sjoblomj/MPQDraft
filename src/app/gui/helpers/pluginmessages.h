/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// pluginmessages.h : What the user is told when plugins can't be used, the same
// from the plugin page and from a quick launch

#ifndef PLUGINMESSAGES_H
#define PLUGINMESSAGES_H

#include "app/gui/helpers/pluginselection.h"

class QWidget;

// A plugin's text, shown as it is rather than as HTML, a line for each of its lines
QString plainHtml(const QString &text);

void showPluginLoadError(QWidget *parent, const QString &path, const QString &error);
void showPluginCrashed(QWidget *parent, const QString &path);

// Tells the user what came of preparing the plugins. Returns whether to go on
// with them, which the user is asked if they only warned. onPage is whether the
// user can change what's ticked.
bool confirmPlugins(QWidget *parent, const PluginSelection::Outcome &outcome, bool onPage);

#endif // PLUGINMESSAGES_H
