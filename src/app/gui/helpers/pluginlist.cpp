/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/helpers/pluginlist.h"
#include "app/gui/helpers/samepath.h"

int PluginList::find(const QString &path) const
{
	for (int i = 0; i < size(); ++i) {
		if (isSamePath(rows[i].path, path)) {
			return i;
		}
	}
	return -1;
}

bool PluginList::needsLoading(const QString &path, bool byUser) const
{
	const int i = find(path);
	if (i < 0) {
		return true;
	}
	switch (rows[i].state) {
	case State::Loaded:
	case State::Incompatible:
		return false;
	case State::Failed:
	case State::Missing:
		return true;
	case State::Crashed:
		return byUser;
	}
	return false;
}

int PluginList::list(const Row &row)
{
	const int i = find(row.path);
	if (i >= 0) {
		rows[i] = row;
		return i;
	}
	rows.push_back(row);
	return size() - 1;
}

void PluginList::remove(int i)
{
	rows.erase(rows.begin() + i);
}

void PluginList::setWanted(int i, bool wanted)
{
	rows[i].wanted = wanted;
}

void PluginList::setCompatible(int i, bool compatible, const QString &reason, const QString &refusal)
{
	Row &row = rows[i];
	if (row.state != State::Loaded && row.state != State::Incompatible) {
		return;
	}
	row.state = compatible ? State::Loaded : State::Incompatible;
	row.reason = compatible ? QString() : reason;
	row.refusal = compatible ? QString() : refusal;
}

QStringList PluginList::tickedPaths() const
{
	QStringList paths;
	for (const Row &row : rows) {
		if (row.isTicked()) {
			paths << row.path;
		}
	}
	return paths;
}
