/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.
*/

#ifndef FUNCTIONCAST_H
#define FUNCTIONCAST_H

// Casts one function pointer type to another, such as GetProcAddress's FARPROC
// to the function's own type, or a hook to FARPROC for an import table. Calling
// through the result is only right if the function really has the type cast to.
// GCC warns about a direct cast between unrelated function types
// (-Wcast-function-type), but not about one that goes through void (*)().
template <typename To, typename From>
inline To FunctionCast(From pfn)
{
	return reinterpret_cast<To>(reinterpret_cast<void (*)()>(pfn));
}

#endif // FUNCTIONCAST_H
