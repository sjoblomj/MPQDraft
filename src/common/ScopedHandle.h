/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.
*/

#ifndef SCOPEDHANDLE_H
#define SCOPEDHANDLE_H

#include <windows.h>

// Owns a handle that CloseHandle closes, such as a file or a file mapping, and
// closes it when it goes out of scope, so that each early return doesn't have
// to. Both NULL and INVALID_HANDLE_VALUE mean there's none, as CreateFile
// fails with the one and most other functions with the other.
class ScopedHandle
{
public:
	explicit ScopedHandle(HANDLE hHandle = NULL) : m_hHandle(hHandle) {}
	~ScopedHandle() { reset(); }

	ScopedHandle(const ScopedHandle&) = delete;
	ScopedHandle& operator=(const ScopedHandle&) = delete;

	ScopedHandle(ScopedHandle&& other) noexcept : m_hHandle(other.release()) {}
	ScopedHandle& operator=(ScopedHandle&& other) noexcept
	{
		if (this != &other)
			reset(other.release());
		return *this;
	}

	HANDLE get() const { return m_hHandle; }
	bool valid() const { return m_hHandle && m_hHandle != INVALID_HANDLE_VALUE; }

	// Gives the handle up without closing it
	HANDLE release()
	{
		HANDLE hHandle = m_hHandle;
		m_hHandle = NULL;
		return hHandle;
	}

	// Closes the handle held, if any, and takes the one given
	void reset(HANDLE hHandle = NULL)
	{
		if (valid())
			CloseHandle(m_hHandle);
		m_hHandle = hHandle;
	}

private:
	HANDLE m_hHandle;
};

#endif // SCOPEDHANDLE_H
