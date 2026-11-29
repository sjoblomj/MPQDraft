/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// SEMPQCreator.cpp - What making SEMPQs does the same on every system. The
// rest is in SEMPQCreator_win.cpp, and SEMPQCreator_other.cpp elsewhere.

#include "sempq/SEMPQCreator.h"
#include "sempq/SEMPQData.h"
#include "core/TextEncoding.h"

std::string cutSEMPQName(const std::string& name, unsigned int codePage)
{
	const size_t maxBytes = sizeof(((STUBDATA*)0)->szCustomName) - 1;
	const unsigned int cp = codePage ? codePage : systemCodePage();

	// Step a whole character at a time, and stop before one that doesn't fit
	size_t end = 0;
	while (end < name.size())
	{
		const unsigned char c = (unsigned char)name[end];
		size_t charSize = 1;
		if (cp == CODE_PAGE_UTF8)
			charSize = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
		else if (isLeadByteIn(cp, (char)c))
			charSize = 2;

		if (end + charSize > maxBytes)
			break;
		end += charSize;
	}

	return name.substr(0, end);
}
