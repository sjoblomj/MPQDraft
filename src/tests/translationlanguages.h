/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// translationlanguages.h : The languages MPQDraft has, from its translations as
// they're built into the test, so a new language is tested without editing it

#ifndef TRANSLATIONLANGUAGES_H
#define TRANSLATIONLANGUAGES_H

#include <QDir>
#include <QStringList>

inline QStringList embeddedLanguages()
{
	QStringList languages;
	const QStringList files = QDir(":/translations").entryList(QStringList() << "mpqdraft_*.qm", QDir::Files, QDir::Name);
	for (QString file : files)
		languages << file.mid((int)strlen("mpqdraft_")).chopped((int)strlen(".qm"));
	return languages;
}

#endif
