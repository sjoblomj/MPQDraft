/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/rememberapplicationdialog.h"
#include "app/gui/helpers/gamedata_qt.h"
#include "app/gui/helpers/quicklaunchicon.h"
#include "app/gui/helpers/wizardwidgets.h"
#include "core/GameData.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

static const int ICON_SIZE = 64;

// The icon of the supported game's component by that name. Returns false if it isn't one.
static bool supportedGameIcon(const QString &name, QString &iconPath)
{
    for (const SupportedGame &game : getSupportedGames()) {
        for (const GameComponent &component : game.components) {
            if (componentDisplayName(game, component) == name) {
                iconPath = getIconPath(component);
                return true;
            }
        }
    }
    return false;
}

// Where the names' icons are kept. As the items' own icons, the combo box would
// also show the chosen one's beside its name.
static const int DropdownIconRole = Qt::UserRole + 1;

// Draws the names in the dropdown with their icons
class DropdownIconDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        option->icon = index.data(DropdownIconRole).value<QIcon>();
        if (!option->icon.isNull()) {
            option->features |= QStyleOptionViewItem::HasDecoration;
        }
    }
};

RememberApplicationDialog::RememberApplicationDialog(const AppSettings::RememberedApplication &program,
                                                     const QStringList &listedNames, QWidget *parent)
    : QDialog(parent), program(program), listedNames(listedNames)
{
    setWindowTitle(tr("Remember Application"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    QVBoxLayout *layout = new QVBoxLayout(this);
    QLabel *explanation = new QLabel(
            tr("Saves the program and the settings you've chosen, so it's listed with the Detected Games. "
            "Choose a game's name to change how MPQDraft starts that game, or type a name of your own "
            "to add another application."), this);
    explanation->setWordWrap(true);
    layout->addWidget(explanation);
    layout->addSpacing(10);

    // The image, beside the name, from the supported games' or typed, and the icon
    QHBoxLayout *content = new QHBoxLayout();
    imageLabel = new QLabel(this);
    imageLabel->setFixedSize(ICON_SIZE, ICON_SIZE);
    imageLabel->setAlignment(Qt::AlignCenter);
    imageLabel->setObjectName("appIconPreview");
    content->addWidget(imageLabel, 0, Qt::AlignTop);
    content->addSpacing(10);

    QVBoxLayout *fields = new QVBoxLayout();
    QLabel *nameLabel = new QLabel(tr("&Name:"), this);
    appNameCombo = new QComboBox(this);
    appNameCombo->setObjectName("appNameCombo");
    appNameCombo->setEditable(true);
    appNameCombo->setInsertPolicy(QComboBox::NoInsert);
    appNameCombo->setIconSize(QSize(24, 24));
    appNameCombo->setItemDelegate(new DropdownIconDelegate(appNameCombo));
    for (const SupportedGame &game : getSupportedGames()) {
        for (const GameComponent &component : game.components) {
            appNameCombo->addItem(componentDisplayName(game, component));
            appNameCombo->setItemData(appNameCombo->count() - 1, QIcon(getIconPath(component)), DropdownIconRole);
        }
    }
    appNameCombo->setCurrentText(program.name);
    nameLabel->setBuddy(appNameCombo);
    fields->addWidget(nameLabel);
    fields->addWidget(appNameCombo);

    // The user's own, which a supported game can have too
    fields->addWidget(new QLabel(tr("Icon (optional):"), this));
    QHBoxLayout *iconRow = new QHBoxLayout();
    iconPathEdit = new QLineEdit(this);
    iconPathEdit->setObjectName("appIconEdit");
    iconPathEdit->setPlaceholderText(tr("Path to icon file"));
    browseIconButton = new QPushButton(tr("Browse &Icon..."), this);
    browseIconButton->setAutoDefault(false);
    iconRow->addWidget(iconPathEdit);
    iconRow->addWidget(browseIconButton);
    fields->addLayout(iconRow);
    content->addLayout(fields, 1);
    layout->addLayout(content);
    layout->addSpacing(10);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    saveButton = buttons->button(QDialogButtonBox::Save);
    saveButton->setObjectName("saveAppButton");
    saveButton->setDefault(true);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &RememberApplicationDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &RememberApplicationDialog::reject);
    connect(browseIconButton, &QPushButton::clicked, this, &RememberApplicationDialog::onBrowseIconClicked);
    connect(iconPathEdit, &QLineEdit::textChanged, this, &RememberApplicationDialog::validate);
    connect(appNameCombo, &QComboBox::currentTextChanged, this, &RememberApplicationDialog::validate);

    appNameCombo->setFocus();
    resize(460, sizeHint().height());
    validate();
}

AppSettings::RememberedApplication RememberApplicationDialog::application() const
{
    AppSettings::RememberedApplication application = program;
    application.name = appNameCombo->currentText().trimmed();
    application.iconPath = iconPathEdit->text().trimmed();
    return application;
}

bool RememberApplicationDialog::canSave() const
{
    // The saved entry replaces a supported game's detected one, path
    // included, so every entry needs an executable
    const AppSettings::RememberedApplication entered = application();
    const QFileInfo file(entered.executablePath);
    return !entered.name.isEmpty()
        && !entered.executablePath.isEmpty() && file.exists() && file.isFile()
        && (entered.iconPath.isEmpty() || iconFileProblem(entered.iconPath).isEmpty());
}

void RememberApplicationDialog::validate()
{
    const QString iconPath = iconPathEdit->text().trimmed();
    markField(iconPathEdit, iconPath.isEmpty() ? QString() : iconFileProblem(iconPath));
    showIcon();
    saveButton->setEnabled(canSave());
}

void RememberApplicationDialog::showIcon()
{
    const AppSettings::RememberedApplication entered = application();
    QString gameIcon;
    QPixmap pixmap;
    if (!entered.iconPath.isEmpty()) {
        // One that can't be used isn't passed over, as it won't be saved
        if (iconFileProblem(entered.iconPath).isEmpty()) {
            pixmap = QPixmap(entered.iconPath);
        }
    } else if (supportedGameIcon(entered.name, gameIcon)) {
        pixmap = QPixmap(gameIcon);
    } else if (QFileInfo(entered.executablePath).isFile()) {
        pixmap = programIcon(entered.executablePath).pixmap(ICON_SIZE, ICON_SIZE);
    }

    if (pixmap.isNull()) {
        imageLabel->clear();
    } else {
        imageLabel->setPixmap(pixmap.scaled(ICON_SIZE, ICON_SIZE, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}

void RememberApplicationDialog::onBrowseIconClicked()
{
    const QString fileName = QFileDialog::getOpenFileName(
        this,
        tr("Select Icon"),
        AppSettings::lastFolder(AppSettings::Folder::RememberedAppIcon),
        iconFilesFilter()
    );
    if (!fileName.isEmpty()) {
        iconPathEdit->setText(fileName);
        AppSettings::setLastFolderOf(AppSettings::Folder::RememberedAppIcon, fileName);
    }
}

void RememberApplicationDialog::accept()
{
    // The registry, where they're kept, doesn't tell names apart by their case
    const QString name = application().name;
    for (const QString &listed : listedNames) {
        if (listed.compare(name, Qt::CaseInsensitive) != 0) {
            continue;
        }
        QMessageBox question(QMessageBox::Question, tr("Replace Application"),
                             tr("\"%1\" is already in the Detected Games list. Do you want to replace it?").arg(listed),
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
