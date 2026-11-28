/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// AnsiPath.h : A path in the system code page, as Windows' A functions take
// it, and so the patcher DLL, Storm and old-style plugins. Most of MPQDraft's
// own text is UTF-8: plugins' descriptions, CoreMessage, what's reported from
// the game. Both are std::string, told apart by comments and by which
// conversion is nearest. This type is where ANSI begins: the patch a game is
// started with (GameLaunch), so the compiler checks the boundary there.
// Turning it into text for the user, or from what the user typed, is explicit.
//
// Storm and old-style plugins need ANSI paths for MPQs and modules; nothing
// else does. The game's own path, the report file, the temporary folder and
// the patcher DLL's path could be wide all the way, which would lift the
// README's restriction for everything but the MPQs and plugin files. That's a
// large change through the patch context and the injector, worth making if
// users with names the system code page lacks (where the temporary folder is)
// turn up.

#ifndef ANSIPATH_H
#define ANSIPATH_H

#include <string>
#include <utility>
#include "core/TextEncoding.h"

class AnsiPath
{
public:
	AnsiPath() = default;
	// A path that's in the system code page already, such as from an A function
	explicit AnsiPath(std::string path) : m_path(std::move(path)) {}
	explicit AnsiPath(const char *lpszPath) : m_path(lpszPath ? lpszPath : "") {}

	// A path in UTF-8. Returns false, leaving path as it was, if a letter in it
	// isn't in the system code page.
	static bool fromUtf8(const std::string &utf8, AnsiPath &path)
	{
		std::string ansi;
		if (!utf8ToAnsi(utf8, ansi))
			return false;
		path.m_path = ansi;
		return true;
	}

	// For the user, or anything else that takes UTF-8
	std::string toUtf8() const { return ansiToUtf8(m_path); }

	const std::string &str() const { return m_path; }
	const char *c_str() const { return m_path.c_str(); }
	bool empty() const { return m_path.empty(); }

	bool operator==(const AnsiPath &other) const { return m_path == other.m_path; }
	bool operator!=(const AnsiPath &other) const { return m_path != other.m_path; }

private:
	std::string m_path;
};

#endif // ANSIPATH_H
