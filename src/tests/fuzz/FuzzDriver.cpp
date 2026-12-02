/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// FuzzDriver.cpp : Runs a fuzz target without libFuzzer, so the targets are
// built and run as tests with any compiler, under the sanitizers where they're
// on. It gives the target each seed, and then a fixed number of changed copies
// of it, made the same way each time, so a failure is seen again on the next
// run. It's a short and shallow fuzz; CI's fuzz job runs the same targets with
// libFuzzer, which searches for itself.
//
// Usage: <target> [--mutations N] <seed file or folder>...
//
// When the input makes the program end, as a sanitizer does when it finds
// something, it's written to crash-<target>-<n>.bin in the current folder,
// which the target, or libFuzzer's build of it, takes as its argument to run
// it again.

#include <stddef.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

// Given by the sanitizers' runtime when there is one, to be told before it ends
// the program
extern "C" void __sanitizer_set_death_callback(void (*callback)(void)) __attribute__((weak));

namespace
{
	std::string programName;
	std::vector<uint8_t> currentInput;
	unsigned long inputNumber = 0;

	void saveCurrentInput()
	{
		const std::string path = "crash-" + programName + "-" + std::to_string(inputNumber) + ".bin";
		FILE *file = fopen(path.c_str(), "wb");
		if (file)
		{
			fwrite(currentInput.data(), 1, currentInput.size(), file);
			fclose(file);
			fprintf(stderr, "The input that ended %s is in %s\n", programName.c_str(), path.c_str());
		}
	}

	// A check in a target that failed (fuzz.h) aborts, which the sanitizers
	// leave to the system
	void abortHandler(int signal)
	{
		saveCurrentInput();
		::signal(signal, SIG_DFL);
		raise(signal);
	}

	void run(const std::vector<uint8_t> &input)
	{
		currentInput = input;
		inputNumber++;
		LLVMFuzzerTestOneInput(input.empty() ? NULL : input.data(), input.size());
	}

	bool readFile(const std::filesystem::path &path, std::vector<uint8_t> &data)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file)
			return false;
		data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		return true;
	}

	// Values that are often where reading goes wrong: limits, signs and sizes
	const uint32_t INTERESTING[] = { 0, 1, 0x7F, 0x80, 0xFF, 0x100, 0x7FFF, 0x8000, 0xFFFF, 0x10000,
		0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF };

	// A copy of the seed with one to four changes, as libFuzzer would make
	std::vector<uint8_t> mutate(std::vector<uint8_t> data, std::mt19937 &random)
	{
		const int changes = 1 + (int)(random() % 4);
		for (int i = 0; i < changes; i++)
		{
			const size_t size = data.size();
			const size_t at = size ? random() % size : 0;
			switch (random() % 8)
			{
			case 0:	// A bit flipped
				if (size)
					data[at] ^= (uint8_t)(1u << (random() % 8));
				break;
			case 1:	// A byte of any value
				if (size)
					data[at] = (uint8_t)random();
				break;
			case 2:	// A byte or a 16- or 32-bit value that's often a limit, little-endian
				if (size)
				{
					const uint32_t value = INTERESTING[random() % (sizeof(INTERESTING) / sizeof(INTERESTING[0]))];
					const size_t width = (size_t)1 << (random() % 3);
					for (size_t b = 0; b < width && at + b < size; b++)
						data[at + b] = (uint8_t)(value >> (8 * b));
				}
				break;
			case 3:	// A byte added
				data.insert(data.begin() + (ptrdiff_t)at, (uint8_t)random());
				break;
			case 4:	// Some bytes taken out
				if (size)
					data.erase(data.begin() + (ptrdiff_t)at, data.begin() + (ptrdiff_t)std::min(size, at + 1 + random() % 16));
				break;
			case 5:	// Cut short
				data.resize(at);
				break;
			case 6:	// Some bytes copied from elsewhere in it
				if (size)
				{
					const size_t from = random() % size;
					const size_t count = std::min<size_t>({ 1 + random() % 32, size - from, size - at });
					memmove(&data[at], &data[from], count);
				}
				break;
			default:	// Some bytes repeated, as text with a line or a section given twice
				if (size)
				{
					const size_t count = std::min<size_t>(1 + random() % 64, size - at);
					std::vector<uint8_t> copy(data.begin() + (ptrdiff_t)at, data.begin() + (ptrdiff_t)(at + count));
					data.insert(data.begin() + (ptrdiff_t)at, copy.begin(), copy.end());
				}
				break;
			}
		}
		return data;
	}
}

int main(int argc, char **argv)
{
	programName = std::filesystem::path(argv[0]).stem().string();
	if (__sanitizer_set_death_callback)
		__sanitizer_set_death_callback(saveCurrentInput);
	signal(SIGABRT, abortHandler);

	unsigned long mutations = 1000;
	std::vector<std::filesystem::path> seeds;
	for (int i = 1; i < argc; i++)
	{
		const std::string argument = argv[i];
		if (argument == "--mutations" && i + 1 < argc)
		{
			mutations = strtoul(argv[++i], NULL, 10);
			continue;
		}
		std::error_code error;
		if (std::filesystem::is_directory(argument, error))
		{
			for (const auto &entry : std::filesystem::recursive_directory_iterator(argument))
				if (entry.is_regular_file())
					seeds.push_back(entry.path());
		}
		else
			seeds.push_back(argument);
	}
	// In order, so the run is the same wherever it is
	std::sort(seeds.begin(), seeds.end());
	if (seeds.empty())
	{
		fprintf(stderr, "Usage: %s [--mutations N] <seed file or folder>...\n", argv[0]);
		return 2;
	}

	for (size_t i = 0; i < seeds.size(); i++)
	{
		std::vector<uint8_t> seed;
		if (!readFile(seeds[i], seed))
		{
			fprintf(stderr, "Can't read %s\n", seeds[i].string().c_str());
			return 2;
		}
		run(seed);
		std::mt19937 random((uint32_t)i + 1);
		for (unsigned long m = 0; m < mutations; m++)
			run(mutate(seed, random));
	}
	printf("%s: ran %lu inputs, from %zu seeds\n", programName.c_str(), inputNumber, seeds.size());
	return 0;
}
