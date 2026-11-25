/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testhelpers.h : Helpers shared between the unit tests

#ifndef TESTHELPERS_H
#define TESTHELPERS_H

#include <QStringList>
#include <string>
#include <vector>
#include "app/cli/CommandParser.h"

// Parses as MPQDraft.cpp hands arguments to the parser: as UTF-8
// Whether these arguments, after the program name, are for the command line
inline bool isCommandLine(const QStringList& arguments)
{
	std::vector<std::string> storage{"MPQDraft"};
	for (const QString& argument : arguments)
		storage.push_back(argument.toUtf8().toStdString());

	std::vector<char*> argv;
	for (std::string& argument : storage)
		argv.push_back(&argument[0]);
	argv.push_back(nullptr);

	return CommandParser::IsCommandLine((int)storage.size(), argv.data());
}

inline bool parseArguments(CommandParser& parser, const QStringList& arguments)
{
	std::vector<std::string> storage{"MPQDraft"};
	for (const QString& argument : arguments)
		storage.push_back(argument.toUtf8().toStdString());

	std::vector<char*> argv;
	for (std::string& argument : storage)
		argv.push_back(&argument[0]);
	argv.push_back(nullptr);

	return parser.ParseCommandLine((int)storage.size(), argv.data());
}

#endif // TESTHELPERS_H
