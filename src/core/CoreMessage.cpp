/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// CoreMessage.cpp : Messages for the user as codes and values. See CoreMessage.h.

#include "core/CoreMessage.h"

const char *coreMessageEnglish(CoreMessageCode code)
{
	switch (code)
	{
#define CORE_MESSAGE_ENGLISH(name, english) case CoreMessageCode::name: return english;
	CORE_MESSAGES(CORE_MESSAGE_ENGLISH)
#undef CORE_MESSAGE_ENGLISH
	default:
		return "";
	}
}

std::string fillCoreMessage(const std::string &text, const std::vector<std::string> &args)
{
	std::string filled;
	for (size_t i = 0; i < text.size(); i++)
	{
		if (text[i] == '%' && i + 1 < text.size() && text[i + 1] >= '1' && text[i + 1] <= '9')
		{
			const size_t index = (size_t)(text[i + 1] - '1');
			if (index < args.size())
				filled += args[index];
			i++;
		}
		else
			filled += text[i];
	}
	return filled;
}

std::string CoreMessage::text() const
{
	std::string result = fillCoreMessage(coreMessageEnglish(code), args);
	for (const CoreMessage &detail : details)
	{
		const std::string detailText = detail.text();
		if (!detailText.empty())
			result += (result.empty() ? "" : " ") + detailText;
	}
	return result;
}
