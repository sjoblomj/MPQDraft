/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// ansitext.h - Conversions between Qt strings and the patcher's strings
//
// The patcher, the SEMPQ creator, PluginManager, Storm and the games all use
// ANSI APIs, so every std::string passed to them must be in the system code
// page, not the UTF-8 that QString::toStdString produces.

#ifndef ANSITEXT_H
#define ANSITEXT_H

#include <QCoreApplication>
#include <QDir>
#include <QString>
#include <string>

// Returns false if the system code page can't represent the text exactly.
// Comparing the round trip also catches "best fit" substitutions, where a
// character is replaced by a similar one and a path would name another file.
inline bool toAnsiText(const QString& text, std::string& ansi)
{
    const QByteArray bytes = text.toLocal8Bit();
    ansi = bytes.toStdString();
    return QString::fromLocal8Bit(bytes) == text;
}

// Same as toAnsiText, and also gives the path the backslashes that
// PathRemoveFileSpec and GetModuleHandle require. Qt's file dialogs and saved
// settings use forward slashes.
inline bool toAnsiPath(const QString& path, std::string& ansi)
{
    return toAnsiText(QDir::toNativeSeparators(path.trimmed()), ansi);
}

inline QString fromAnsi(const std::string& ansi)
{
    return QString::fromLocal8Bit(ansi.data(), static_cast<int>(ansi.size()));
}

inline QString unsupportedTextMessage(const QString& text)
{
    return QCoreApplication::translate("AnsiText",
        "\"%1\" contains characters that can't be used with this system's language settings. "
        "Rename it, or change the system locale in Windows.").arg(text);
}

#endif // ANSITEXT_H
