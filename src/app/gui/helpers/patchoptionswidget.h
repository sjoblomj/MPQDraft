/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// patchoptionswidget.h : What a program the user gives is started with: its
// parameters, the shunt count, and whether MPQDraft goes into the processes it
// starts and uses extended redirection, each with its help. The patch wizard's
// custom target has it, and the SEMPQ wizard's custom registry and custom
// target.

#ifndef PATCHOPTIONSWIDGET_H
#define PATCHOPTIONSWIDGET_H

#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;

class PatchOptionsWidget : public QWidget
{
    Q_OBJECT

public:
    // Starts with no parameters, a shunt count of 0, spawning, and extended
    // redirection as a program that isn't a supported game has it
    explicit PatchOptionsWidget(QWidget *parent = nullptr);

    QString parameters() const;
    void setParameters(const QString &parameters);
    int shuntCount() const;
    void setShuntCount(int shuntCount);
    bool noSpawning() const;
    void setNoSpawning(bool noSpawning);
    bool extendedRedir() const;
    void setExtendedRedir(bool extendedRedir);

    // Shows, in grey beside each option, what the game, by its name, has
    void showReference(const QString &gameName, int shuntCount, bool noSpawning, bool extendedRedir);

signals:
    // Any of them was changed, by the user or by a setter
    void changed();
    // Extended redirection was turned on or off. It comes before changed().
    void extendedRedirToggled(bool checked);

private:
    QLineEdit *parametersEdit;
    QSpinBox *shuntCountSpinBox;
    QCheckBox *noSpawningCheckbox;
    QCheckBox *extendedRedirCheckbox;
    QLabel *shuntCountReference;
    QLabel *noSpawningReference;
    QLabel *extendedRedirReference;
};

#endif // PATCHOPTIONSWIDGET_H
