/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// nostormgame.cpp : A stand-in for a game that doesn't use Storm, for testing
// that plugins still work in it. It ignores its arguments, and only adds
// "finished=1" to the file named by MPQDRAFT_TEST_REPORT, as the dummy game
// does when it gets to the end.

#include <stdio.h>
#include <stdlib.h>

int main()
{
	const char* lpszPath = getenv("MPQDRAFT_TEST_REPORT");
	FILE* pFile = lpszPath ? fopen(lpszPath, "a") : NULL;
	if (pFile)
	{
		fprintf(pFile, "finished=1\n");
		fclose(pFile);
	}
	return 0;
}
