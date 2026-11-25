/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// ansilengthvalidator.h - Limits a line edit to a number of bytes in ANSI
//
// The SEMPQ's name is stored in a fixed number of bytes in the system code
// page, where a Chinese, Japanese or Korean character takes two or more.
// codePage 0 is the system's ANSI code page.

#ifndef ANSILENGTHVALIDATOR_H
#define ANSILENGTHVALIDATOR_H

#include <QValidator>
#ifdef _WIN32
#include <windows.h>
#endif

class AnsiLengthValidator : public QValidator
{
public:
    AnsiLengthValidator(int maxBytes, unsigned int codePage = 0, QObject *parent = nullptr)
        : QValidator(parent), maxBytes(maxBytes), codePage(codePage) {}

    // An edit that makes the text too long loses what was just typed or
    // pasted, from the cursor back, until the text fits
    State validate(QString &input, int &pos) const override
    {
        while (ansiLength(input) > maxBytes) {
            if (pos <= 0) {
                return Invalid;
            }
            const int charSize = (pos >= 2 && input.at(pos - 1).isLowSurrogate() && input.at(pos - 2).isHighSurrogate()) ? 2 : 1;
            input.remove(pos - charSize, charSize);
            pos -= charSize;
        }
        return Acceptable;
    }

private:
    int ansiLength(const QString &text) const
    {
#ifdef _WIN32
        return WideCharToMultiByte(codePage, 0, reinterpret_cast<const wchar_t *>(text.utf16()), text.size(),
                                   NULL, 0, NULL, NULL);
#else
        return text.toLocal8Bit().size();
#endif
    }

    int maxBytes;
    unsigned int codePage;
};

#endif // ANSILENGTHVALIDATOR_H
