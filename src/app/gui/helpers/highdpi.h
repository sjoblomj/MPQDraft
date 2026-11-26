/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// highdpi.h - Scaling the GUI with the screen's DPI
//
// Text is sized in points, so it grows with the DPI by itself, but images and
// icons are sized in pixels. Without this, Qt 5 leaves them at their 96 DPI size
// and they look tiny next to the text on high-DPI screens. Qt 6 always scales.
// Must be called before the QApplication is created.

#ifndef HIGHDPI_H
#define HIGHDPI_H

#include <QGuiApplication>

inline void enableHighDpiScaling()
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    // Scale by e.g. 2.5 at 240 DPI, rather than rounding to 2 or 3
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
}

#endif // HIGHDPI_H
