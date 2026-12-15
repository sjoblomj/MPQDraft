/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/quicklaunchdialog.h"
#include "app/gui/helpers/quicklaunchicon.h"
#include "app/gui/helpers/wizardwidgets.h"
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

static const int ICON_SIZE = 64;

QuickLaunchDialog::QuickLaunchDialog(const AppSettings::QuickLaunch &launch, QWidget *parent)
    : QDialog(parent), launch(launch)
{
    setWindowTitle(tr("Add to Quick Launch"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    QVBoxLayout *layout = new QVBoxLayout(this);
    QLabel *explanation = new QLabel(tr("Saves the game, MPQs and plugins you've chosen, so you can launch them "
                                        "again from the wizard's first page."), this);
    explanation->setWordWrap(true);
    layout->addWidget(explanation);
    layout->addSpacing(10);

    // The icon, beside both fields
    QHBoxLayout *content = new QHBoxLayout();
    iconLabel = new QLabel(this);
    iconLabel->setFixedSize(ICON_SIZE, ICON_SIZE);
    iconLabel->setAlignment(Qt::AlignCenter);
    content->addWidget(iconLabel, 0, Qt::AlignTop);
    content->addSpacing(10);

    QVBoxLayout *fields = new QVBoxLayout();
    QLabel *nameLabel = new QLabel(tr("&Name:"), this);
    nameEdit = new QLineEdit(launch.program.name, this);
    nameEdit->setObjectName("quickLaunchNameEdit");
    nameEdit->selectAll();
    nameLabel->setBuddy(nameEdit);
    fields->addWidget(nameLabel);
    fields->addWidget(nameEdit);

    fields->addWidget(new QLabel(tr("Icon (optional):"), this));
    QHBoxLayout *iconRow = new QHBoxLayout();
    iconEdit = new QLineEdit(launch.iconPath, this);
    iconEdit->setObjectName("quickLaunchIconEdit");
    iconEdit->setPlaceholderText(tr("The mod's icon"));
    QPushButton *browseButton = new QPushButton(tr("Browse &Icon..."), this);
    browseButton->setAutoDefault(false);
    iconRow->addWidget(iconEdit);
    iconRow->addWidget(browseButton);
    fields->addLayout(iconRow);
    content->addLayout(fields, 1);
    layout->addLayout(content);
    layout->addSpacing(10);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    saveButton = buttons->button(QDialogButtonBox::Save);
    saveButton->setDefault(true);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QuickLaunchDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QuickLaunchDialog::reject);
    connect(browseButton, &QPushButton::clicked, this, &QuickLaunchDialog::onBrowseClicked);
    connect(nameEdit, &QLineEdit::textChanged, this, &QuickLaunchDialog::validate);
    connect(iconEdit, &QLineEdit::textChanged, this, &QuickLaunchDialog::validate);

    nameEdit->setFocus();
    resize(460, sizeHint().height());
    validate();
}

AppSettings::QuickLaunch QuickLaunchDialog::quickLaunch() const
{
    AppSettings::QuickLaunch result = launch;
    result.name = nameEdit->text().trimmed();
    result.iconPath = iconEdit->text().trimmed();
    return result;
}

void QuickLaunchDialog::validate()
{
    const AppSettings::QuickLaunch entered = quickLaunch();
    QString problem;
    if (!entered.iconPath.isEmpty()) {
        problem = fileProblem(entered.iconPath);
        if (problem.isEmpty() && iconFileImage(entered.iconPath, ICON_SIZE).isNull()) {
            problem = tr("The file isn't an image MPQDraft can show");
        }
    }
    markField(iconEdit, problem);
    iconLabel->setPixmap(quickLaunchIcon(entered).pixmap(ICON_SIZE, ICON_SIZE));
    saveButton->setEnabled(!entered.name.isEmpty() && problem.isEmpty());
}

void QuickLaunchDialog::onBrowseClicked()
{
    const QString fileName = QFileDialog::getOpenFileName(
        this,
        tr("Select Icon"),
        AppSettings::lastFolder(AppSettings::Folder::QuickLaunchIcon),
        tr("Images (*.png *.jpg *.jpeg *.bmp *.gif *.svg *.ico);;All Files (*.*)")
    );
    if (!fileName.isEmpty()) {
        iconEdit->setText(fileName);
        AppSettings::setLastFolderOf(AppSettings::Folder::QuickLaunchIcon, fileName);
    }
}

void QuickLaunchDialog::accept()
{
    const QString name = quickLaunch().name;
    for (const AppSettings::QuickLaunch &saved : AppSettings::quickLaunches()) {
        if (!AppSettings::isSameQuickLaunch(saved.name, name)) {
            continue;
        }
        QMessageBox question(QMessageBox::Question, tr("Replace Quick Launch"),
                             tr("There's already a quick launch named \"%1\". Do you want to replace it?").arg(saved.name),
                             QMessageBox::Yes | QMessageBox::No, this);
        question.setTextFormat(Qt::PlainText);
        question.setDefaultButton(QMessageBox::No);
        if (question.exec() != QMessageBox::Yes) {
            return;
        }
        break;
    }
    QDialog::accept();
}
