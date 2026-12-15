/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// The plugin page's rows: each plugin listed, what became of it, and whether
// the user wants it. The page draws them into its list.

#ifndef PLUGINLIST_H
#define PLUGINLIST_H

#include <QString>
#include <QStringList>
#include <vector>

class PluginList
{
public:
	enum class State {
		Loaded,        // Loaded, and can be used with what the wizard is set to
		Incompatible,  // Loaded, but can't be used with what the wizard is set to
		Failed,        // Failed to load
		Missing,       // Its file isn't there now
		Crashed        // Crashed MPQDraft as it was loaded, so isn't loaded again
	};

	struct Row {
		QString path;
		State state = State::Failed;
		// Whether it's ticked, or for one that can't be ticked now, whether it
		// was, for when it can be again
		bool wanted = false;
		// For one that loaded: its name, its heading, which starts with the
		// name, and has its version and file too, and its author and
		// description, a line each, for those it has
		QString name;
		QString heading;
		QString details;
		// Whether it's known to only have the old plugin interface
		bool oldStyle = false;
		// For one that can't be used with what the wizard is set to: why, and
		// the plugin's own words on it, if it gave any
		QString reason;
		QString refusal;

		static Row of(const QString &path, State state, bool wanted)
		{
			Row row;
			row.path = path;
			row.state = state;
			row.wanted = wanted;
			return row;
		}

		bool isTickable() const { return state == State::Loaded; }
		bool isTicked() const { return isTickable() && wanted; }
	};

	int size() const { return (int)rows.size(); }
	const Row &at(int i) const { return rows[i]; }

	// The row of the plugin at the path, or -1. Paths are compared as Windows
	// does.
	int find(const QString &path) const;

	// Whether the plugin must be loaded to list it: one that isn't listed, or
	// failed to load or wasn't found, which may have been put right meanwhile.
	// One that crashed MPQDraft is loaded again only when the user adds it again.
	bool needsLoading(const QString &path, bool byUser) const;

	// Lists a plugin, in its place if it's listed, or last. Returns its row.
	int list(const Row &row);
	void remove(int i);

	// The user's tick, or the one the settings had
	void setWanted(int i, bool wanted);

	// Whether a plugin that loaded can be used with what the wizard is set to.
	// One that can't isn't ticked, but stays wanted, for when it can be again.
	// Rows of plugins that didn't load are left as they are.
	void setCompatible(int i, bool compatible, const QString &reason = QString(), const QString &refusal = QString());

	// The paths of the ticked plugins, as listed
	QStringList tickedPaths() const;

private:
	std::vector<Row> rows;
};

#endif // PLUGINLIST_H
