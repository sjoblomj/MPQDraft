/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// pathlabel.h : A label showing a path, cut short where it doesn't fit

#ifndef PATHLABEL_H
#define PATHLABEL_H

#include <QLabel>
#include <QString>

class QMenu;

// Shows a path on one line. One that doesn't fit is cut short in the middle,
// and is whole in the tooltip. Its menu copies it.
class PathLabel : public QLabel
{
    Q_OBJECT

public:
    explicit PathLabel(QWidget *parent = nullptr);

    QString path() const { return fullPath; }
    void setPath(const QString &path);

    // The menu that right-clicking shows, for the caller to own, or null without a path
    QMenu *createContextMenu();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    QString fullPath;

    void updateText();
};

#endif // PATHLABEL_H
