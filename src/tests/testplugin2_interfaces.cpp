/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// testplugin2_interfaces.cpp : Interfaces the new-style test plugins provide
// for each other in the game; see testplugin.h.
//
// MPQDRAFT_TEST_INTERFACE makes the plugin use the interfaces plugins provide
// for each other, when it's initialized in a game. It's a list:
//   "provide" provides versions 1 and 2 of an interface, whose one function
//   gives "<the plugin's file name>:v<version>". Each is reported as
//   "plugin.interface.provide.<version>=1", or "error <code>".
//   "errors" tries what should be refused, reporting the error codes as
//   "interface.error.<case>=<code>", or "worked": "twice" for version 1
//   again, "nointerface" for a NULL interface, "noserver" and "getnoserver"
//   for providing and getting with a NULL server, and "getnoid" for getting
//   with a NULL ID. "interface.error.twice.kept" is what the plugin's own
//   version 1 gives afterwards. Then it provides versions from 1000 until
//   it's refused, reporting "interface.error.full=<how many worked>:<code>".
// MPQDRAFT_TEST_INTERFACE_FROM is the ID of a plugin whose interface the
// plugin asks for when it's initialized, and again when the game exits, in
// the version MPQDRAFT_TEST_INTERFACE_VERSION gives, or else 1. It reports
// "interface.init=<own file name>:<what the interface's function gives>" and
// "interface.exit=" likewise, or "<own file name>:error <code>". If the
// server has no such functions, it reports "plugin.interface=unsupported".

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tests/testplugin.h"

// What the plugin provides for the others
struct TESTINTERFACE
{
	DWORD cbSize;
	// Writes "<the providing plugin's file name>:v<version>" to lpszText
	void (WINAPI *Describe)(char* lpszText, DWORD nSize);
};

static void WINAPI describeV1(char* lpszText, DWORD nSize)
{
	snprintf(lpszText, nSize, "%s:v1", ownFileName().c_str());
}

static void WINAPI describeV2(char* lpszText, DWORD nSize)
{
	snprintf(lpszText, nSize, "%s:v2", ownFileName().c_str());
}

static TESTINTERFACE g_interfaceV1 = { sizeof(TESTINTERFACE), describeV1 };
static TESTINTERFACE g_interfaceV2 = { sizeof(TESTINTERFACE), describeV2 };

static bool interfaces(const char* lpszWhat)
{
	char szWhat[128] = "";
	GetEnvironmentVariableA("MPQDRAFT_TEST_INTERFACE", szWhat, sizeof(szWhat));
	return strstr(szWhat, lpszWhat) != NULL;
}

static bool hasInterfaceFunctions()
{
	return g_lpServer && g_lpServer->cbSize >= MPQDRAFTSERVER2_SIZE_V1 && g_lpServer->ProvideInterface && g_lpServer->GetPluginInterface;
}

// What the interface says of itself, or the error if there's none
static std::string describeInterface(const void* lpInterface)
{
	if (!lpInterface)
		return "error " + std::to_string(GetLastError());

	char szText[MAX_PATH + 16] = "";
	((const TESTINTERFACE*)lpInterface)->Describe(szText, sizeof(szText));
	return szText;
}

void askForInterface(const char* lpszKey)
{
	char szFrom[128] = "", szVersion[16] = "";
	if (!GetEnvironmentVariableA("MPQDRAFT_TEST_INTERFACE_FROM", szFrom, sizeof(szFrom)) || !hasInterfaceFunctions())
		return;
	const DWORD dwVersion = GetEnvironmentVariableA("MPQDRAFT_TEST_INTERFACE_VERSION", szVersion, sizeof(szVersion))
		? (DWORD)strtoul(szVersion, NULL, 10) : 1;

	SetLastError(0);
	const void* lpInterface = g_lpServer->GetPluginInterface(g_lpServer, szFrom, dwVersion);
	report((std::string(lpszKey) + "=" + ownFileName() + ":" + describeInterface(lpInterface)).c_str());
}

static void provideInterface(DWORD dwVersion, TESTINTERFACE* lpInterface)
{
	std::string line = "plugin.interface.provide." + std::to_string(dwVersion) + "=";
	if (g_lpServer->ProvideInterface(g_lpServer, dwVersion, lpInterface))
		line += "1";
	else
		line += "error " + std::to_string(GetLastError());
	report(line.c_str());
}

static void tryProvide(const char* lpszCase, const MPQDRAFTSERVER2* lpServer, DWORD dwVersion, void* lpInterface)
{
	SetLastError(0);
	std::string line = "interface.error." + std::string(lpszCase) + "=";
	if (g_lpServer->ProvideInterface(lpServer, dwVersion, lpInterface))
		line += "worked";
	else
		line += std::to_string(GetLastError());
	report(line.c_str());
}

static void tryGet(const char* lpszCase, const MPQDRAFTSERVER2* lpServer, LPCSTR lpszPluginID)
{
	SetLastError(0);
	std::string line = "interface.error." + std::string(lpszCase) + "=";
	if (g_lpServer->GetPluginInterface(lpServer, lpszPluginID, 1))
		line += "worked";
	else
		line += std::to_string(GetLastError());
	report(line.c_str());
}

void useInterfaces()
{
	if (!isSet("MPQDRAFT_TEST_INTERFACE") && !isSet("MPQDRAFT_TEST_INTERFACE_FROM"))
		return;
	if (!hasInterfaceFunctions())
	{
		report("plugin.interface=unsupported");
		return;
	}

	if (interfaces("provide"))
	{
		provideInterface(1, &g_interfaceV1);
		provideInterface(2, &g_interfaceV2);
	}
	askForInterface("interface.init");

	if (interfaces("errors"))
	{
		const std::string ownID = g_lpServer->nPlugins ? g_lpServer->lpPlugins[0].lpszID : "";
		tryProvide("twice", g_lpServer, 1, &g_interfaceV2);
		report(("interface.error.twice.kept=" + describeInterface(g_lpServer->GetPluginInterface(g_lpServer, ownID.c_str(), 1))).c_str());
		tryProvide("nointerface", g_lpServer, 3, NULL);
		tryProvide("noserver", NULL, 3, &g_interfaceV1);
		tryGet("getnoserver", NULL, ownID.c_str());
		tryGet("getnoid", g_lpServer, NULL);

		DWORD nProvided = 0;
		SetLastError(0);
		while (nProvided < 1000 && g_lpServer->ProvideInterface(g_lpServer, 1000 + nProvided, &g_interfaceV1))
			nProvided++;
		report(("interface.error.full=" + std::to_string(nProvided) + ":" + std::to_string(GetLastError())).c_str());
	}
}
