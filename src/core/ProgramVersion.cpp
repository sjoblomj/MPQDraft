/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "core/ProgramVersion.h"

#ifdef _WIN32
#include <windows.h>
#include <vector>

std::string getProgramVersion(const std::string &path) {
    if (path.empty()) {
        return std::string();
    }
    DWORD dwHandle = 0;
    const DWORD nSize = GetFileVersionInfoSizeA(path.c_str(), &dwHandle);
    if (nSize == 0) {
        return std::string();
    }
    std::vector<char> data(nSize);
    VS_FIXEDFILEINFO *lpInfo = nullptr;
    UINT nInfoSize = 0;
    if (!GetFileVersionInfoA(path.c_str(), 0, nSize, data.data())
        || !VerQueryValueA(data.data(), "\\", (LPVOID *)&lpInfo, &nInfoSize)
        || !lpInfo || nInfoSize < sizeof(VS_FIXEDFILEINFO)) {
        return std::string();
    }
    return std::to_string(HIWORD(lpInfo->dwFileVersionMS)) + "." + std::to_string(LOWORD(lpInfo->dwFileVersionMS)) + "."
        + std::to_string(HIWORD(lpInfo->dwFileVersionLS)) + "." + std::to_string(LOWORD(lpInfo->dwFileVersionLS));
}

#else

std::string getProgramVersion(const std::string &path) {
    (void)path;
    return std::string();
}

#endif
