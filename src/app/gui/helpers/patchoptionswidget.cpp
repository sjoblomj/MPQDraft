/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "patchoptionswidget.h"
#include "wizardwidgets.h"
#include "core/GameData.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QVBoxLayout>
#include <climits>

// A grey label beside an option, empty until showReference
static QLabel *referenceLabel(const char *name, QWidget *parent)
{
    QLabel *label = new QLabel(parent);
    label->setObjectName(name);
    label->setStyleSheet("QLabel { color: #808080; }");
    return label;
}

// A row of the widget: the first widget, its help, and what's beside it, if anything
static QHBoxLayout *row(QWidget *first, QLabel *help, QLabel *reference = nullptr)
{
    QHBoxLayout *layout = new QHBoxLayout();
    layout->addWidget(first);
    layout->addWidget(help);
    if (reference) {
        layout->addWidget(reference);
    }
    layout->addStretch();
    return layout;
}

PatchOptionsWidget::PatchOptionsWidget(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    QLabel *parametersLabel = new QLabel(tr("Command-Line Parameters (optional):"), this);
    layout->addLayout(row(parametersLabel, createHelpLabel(
        tr("<b>Command-Line Parameters</b><br><br>"
        "Optional arguments that will be passed to the target executable when it launches.<br><br>"
        "These parameters are passed directly to the game executable and have no effect on MPQDraft itself."), this)));
    parametersEdit = new QLineEdit(this);
    parametersEdit->setObjectName("parametersEdit");
    parametersLabel->setBuddy(parametersEdit);
    layout->addWidget(parametersEdit);
    setFocusProxy(parametersEdit);

    layout->addSpacing(10);

    QLabel *shuntCountLabel = new QLabel(tr("Shunt Count:"), this);
    layout->addLayout(row(shuntCountLabel, createHelpLabel(
        tr("<b>Shunt Count</b><br><br>"
        "The number of times the game restarts itself before MPQDraft activates patching.<br><br>"
        "<b>0 (default):</b> Patch every copy of the game that's started. Use this for most games. "
        "It also works for games that restart themselves.<br><br>"
        "<b>1:</b> Wait for the game to restart itself once before activating, so that only the restarted game "
        "is patched. Some games, such as Hellfire and Diablo 1.09, restart themselves once as soon as they're "
        "started. If the game doesn't restart itself, as Diablo 1.00 doesn't, nothing is patched.<br><br>"
        "<b>Higher values:</b> Rarely needed, but available if a game restarts multiple times "
        "during its startup sequence."), this)));
    shuntCountSpinBox = new QSpinBox(this);
    shuntCountSpinBox->setObjectName("shuntCountSpinBox");
    shuntCountSpinBox->setRange(0, INT_MAX);
    shuntCountLabel->setBuddy(shuntCountSpinBox);
    QHBoxLayout *shuntCountLayout = new QHBoxLayout();
    shuntCountLayout->addWidget(shuntCountSpinBox);
    shuntCountReference = referenceLabel("shuntCountReference", this);
    shuntCountLayout->addWidget(shuntCountReference);
    shuntCountLayout->addStretch();
    layout->addLayout(shuntCountLayout);

    layout->addSpacing(10);

    layout->addWidget(new QLabel(tr("<b>Advanced Flags:</b>"), this));

    noSpawningCheckbox = new QCheckBox(tr("Do not inject into child processes"), this);
    noSpawningCheckbox->setObjectName("noSpawningCheckbox");
    noSpawningReference = referenceLabel("noSpawningReference", this);
    layout->addLayout(row(noSpawningCheckbox, createHelpLabel(
        tr("<b>Do Not Inject Into Child Processes (MPQD_NO_SPAWNING)</b><br><br>"
        "By default, MPQDraft injects itself into any child processes created by the game. "
        "This ensures that patches work even if the game launches additional executables.<br><br>"
        "<b>When to enable:</b> Some games launch helper processes (updaters, launchers, "
        "crash reporters) that don't need patching and may cause issues if MPQDraft injects "
        "into them. Enable this flag to prevent injection into child processes. A game that "
        "restarts itself is still patched.<br><br>"
        "<b>When to disable (default):</b> Most games work fine with child process injection, "
        "and some games require it for patches to work correctly."), this), noSpawningReference));

    extendedRedirCheckbox = new QCheckBox(tr("Use extended file redirection"), this);
    extendedRedirCheckbox->setObjectName("extendedRedirCheckbox");
    extendedRedirCheckbox->setChecked(defaultExtendedRedir(nullptr));
    extendedRedirReference = referenceLabel("extendedRedirReference", this);
    layout->addLayout(row(extendedRedirCheckbox, createHelpLabel(
        tr("<b>Extended File Redirection (MPQD_EXTENDED_REDIR)</b><br><br>"
        "Blizzard games use Storm.dll to access MPQ archives. Some Storm functions "
        "(like SFileOpenFileEx) can bypass the normal MPQ priority chain by accepting "
        "a specific archive handle.<br><br>"
        "When enabled, MPQDraft hooks these functions to force them to search through "
        "the entire MPQ priority chain (including your custom MPQs), even when the game "
        "tries to read from a specific archive.<br><br>"
        "<b>When to enable:</b> Most Blizzard games including StarCraft and Warcraft III "
        "require this for mods to work correctly.<br><br>"
        "<b>When to disable:</b> Only disable if you're certain the target program doesn't "
        "use these Storm functions, or if you experience compatibility issues."), this), extendedRedirReference));

    connect(parametersEdit, &QLineEdit::textChanged, this, &PatchOptionsWidget::changed);
    connect(shuntCountSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), this, &PatchOptionsWidget::changed);
    connect(noSpawningCheckbox, &QCheckBox::toggled, this, &PatchOptionsWidget::changed);
    connect(extendedRedirCheckbox, &QCheckBox::toggled, this, [this](bool checked) {
        emit extendedRedirToggled(checked);
        emit changed();
    });
}

QString PatchOptionsWidget::parameters() const
{
    return parametersEdit->text();
}

void PatchOptionsWidget::setParameters(const QString &parameters)
{
    parametersEdit->setText(parameters);
}

int PatchOptionsWidget::shuntCount() const
{
    return shuntCountSpinBox->value();
}

void PatchOptionsWidget::setShuntCount(int shuntCount)
{
    shuntCountSpinBox->setValue(shuntCount);
}

bool PatchOptionsWidget::noSpawning() const
{
    return noSpawningCheckbox->isChecked();
}

void PatchOptionsWidget::setNoSpawning(bool noSpawning)
{
    noSpawningCheckbox->setChecked(noSpawning);
}

bool PatchOptionsWidget::extendedRedir() const
{
    return extendedRedirCheckbox->isChecked();
}

void PatchOptionsWidget::setExtendedRedir(bool extendedRedir)
{
    extendedRedirCheckbox->setChecked(extendedRedir);
}

void PatchOptionsWidget::showReference(const QString &gameName, int shuntCount, bool noSpawning, bool extendedRedir)
{
    shuntCountReference->setText(QString("%1: %2").arg(gameName).arg(shuntCount));
    noSpawningReference->setText((noSpawning ? tr("%1: Yes") : tr("%1: No")).arg(gameName));
    extendedRedirReference->setText((extendedRedir ? tr("%1: Yes") : tr("%1: No")).arg(gameName));
}
