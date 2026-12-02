/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// fuzz.h : For the fuzz targets, each a file of its own with one
// LLVMFuzzerTestOneInput, which libFuzzer or FuzzDriver.cpp calls with each
// input. Besides what the sanitizers find, a target checks what has to be so
// whatever the input, such as reading what was written giving it back.

#ifndef FUZZ_H
#define FUZZ_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>

// Ends the program, which libFuzzer and FuzzDriver take as a failure, keeping
// the input, unless the condition holds
#define FUZZ_CHECK(condition) \
	do { \
		if (!(condition)) \
		{ \
			fprintf(stderr, "%s:%d: fuzz check failed: %s\n", __FILE__, __LINE__, #condition); \
			abort(); \
		} \
	} while (0)

inline std::string fuzzText(const uint8_t *data, size_t size)
{
	return size ? std::string((const char *)data, size) : std::string();
}

#endif // FUZZ_H
