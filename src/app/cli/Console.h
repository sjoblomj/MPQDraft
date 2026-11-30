/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// Console.h : Lets the command line's output be read in the terminal it was
// started from.
//
// MPQDraft is a windowed program, so that no terminal window opens with its
// wizards. Windows gives such a program no terminal, even when it's started
// from one: what it prints is lost, unless its output is sent to a file or
// another program. The command line connects itself to the terminal instead.
//
// The terminal doesn't wait for a windowed program, so its prompt comes back
// at once, and the output follows it. "start /wait MPQDraft.exe ..." makes
// cmd.exe wait.

#ifndef CONSOLE_H
#define CONSOLE_H

// Connects stdout and stderr to the terminal of the program that started
// this one, each unless it's already sent somewhere, such as to a file. The
// terminal is set to show text in the system code page, which is what the
// command line prints. Does nothing if there's no such terminal.
void attachToParentConsole();

// Puts the terminal back as it was, before the program ends. When the command
// failed, and what it printed had nowhere to go, as when MPQDraft was started
// from a shortcut, it's shown in a message box instead.
void detachFromParentConsole(int nExitCode);

// Prints what the command line tells the user, as printf does, and writes the
// same to the debug log, if it's on, so the log has everything the user saw
void cliPrint(const char* lpszFormat, ...)
#ifdef __GNUC__
	__attribute__((format(printf, 1, 2)))
#endif
	;

// As cliPrint, to standard error, for what went wrong
void cliPrintError(const char* lpszFormat, ...)
#ifdef __GNUC__
	__attribute__((format(printf, 1, 2)))
#endif
	;

#endif // CONSOLE_H
