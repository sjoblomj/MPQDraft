/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "rememberapplicationwidget.h"
#include "appsettings.h"
#include "gamedata_qt.h"
#include "patchoptionswidget.h"
#include "quicklaunchicon.h"
#include "wizardwidgets.h"
#include "core/GameData.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

// "Game Name - Component Name", or just "Game Name" for a game of one component
static QString componentDisplayName(const SupportedGame &game, const GameComponent &component)
{
    QString displayName = QString::fromStdString(game.gameName);
    if (game.components.size() != 1) {
        displayName += " - " + QString::fromStdString(component.componentName);
    }
    return displayName;
}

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

// Keeps its room in the layout while it's hidden, so the layout doesn't jump
static void retainSizeWhenHidden(QWidget *widget)
{
    QSizePolicy policy = widget->sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    widget->setSizePolicy(policy);
}

RememberApplicationWidget::RememberApplicationWidget(QLineEdit *programPath, PatchOptionsWidget *options, QWidget *parent)
    : QWidget(parent), programPath(programPath), options(options)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    QPushButton *toggle = new QPushButton(tr("&Remember Application"), this);
    toggle->setIcon(style()->standardIcon(QStyle::SP_ArrowRight));
    toggle->setFlat(true);
    toggle->setStyleSheet("QPushButton { text-align: left; font-weight: bold; }");
    toggle->setCursor(Qt::PointingHandCursor);
    layout->addWidget(toggle);

    QWidget *content = new QWidget(this);
    content->setVisible(false);
    QVBoxLayout *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(20, 0, 0, 0);
    layout->addWidget(content);

    connect(toggle, &QPushButton::clicked, this, [this, toggle, content]() {
        const bool wasVisible = content->isVisible();
        content->setVisible(!wasVisible);
        toggle->setIcon(style()->standardIcon(wasVisible ? QStyle::SP_ArrowRight : QStyle::SP_ArrowDown));
    });

    QWidget *infoWidget = new QWidget(content);
    infoWidget->setStyleSheet(
        "QWidget { "
        "background-color: #d1ecf1; "
        "border: 1px solid #17a2b8; "
        "border-radius: 4px; "
        "}");
    QHBoxLayout *infoLayout = new QHBoxLayout(infoWidget);
    infoLayout->setContentsMargins(10, 10, 10, 10);
    infoLayout->setSpacing(8);

    QLabel *infoIcon = new QLabel(infoWidget);
    infoIcon->setPixmap(QPixmap(":/icons/save-to-list.svg").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    infoIcon->setAlignment(Qt::AlignTop);
    infoIcon->setStyleSheet("QLabel { background-color: transparent; border: none; }");
    infoIcon->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    infoLayout->addWidget(infoIcon);

    QLabel *infoLabel = new QLabel(
            tr("Save the above custom executable configuration to make it appear in the Detected Games list. "
            "You can override settings for pre-configured games or add entirely new applications. "
            "The data is saved to the Windows Registry.<br><br>"
            "Choose an existing game from the dropdown to override its settings, or type a new name to add "
            "a custom application."), infoWidget);
    infoLabel->setWordWrap(true);
    infoLabel->setStyleSheet("QLabel { color: #0c5460; background-color: transparent; border: none; }");
    infoLayout->addWidget(infoLabel, 1);

    contentLayout->addWidget(infoWidget);
    contentLayout->addSpacing(10);

    // The name, from the supported games' or typed, beside its image
    QHBoxLayout *nameImageLayout = new QHBoxLayout();
    QVBoxLayout *nameLayout = new QVBoxLayout();
    nameLayout->addWidget(new QLabel(tr("Application Name:"), content));

    appNameCombo = new QComboBox(content);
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
    nameLayout->addWidget(appNameCombo);
    nameImageLayout->addLayout(nameLayout);
    nameImageLayout->addSpacing(10);

    imageLabel = new QLabel(content);
    imageLabel->setFixedSize(64, 64);
    imageLabel->setAlignment(Qt::AlignCenter);
    imageLabel->setObjectName("appIconPreview");
    imageLabel->setStyleSheet("QLabel { border: 1px solid #ccc; }");
    nameImageLayout->addWidget(imageLabel);

    contentLayout->addLayout(nameImageLayout);
    contentLayout->addSpacing(10);

    // The icon of an application that isn't a supported game, shown only for one
    iconPathLabel = new QLabel(tr("Application icon (optional):"), content);
    contentLayout->addWidget(iconPathLabel);

    QHBoxLayout *iconPathLayout = new QHBoxLayout();
    iconPathEdit = new QLineEdit(content);
    iconPathEdit->setObjectName("appIconEdit");
    iconPathEdit->setPlaceholderText(tr("Path to icon file"));
    browseIconButton = new QPushButton(tr("Browse &Icon..."), content);
    iconPathLayout->addWidget(iconPathEdit);
    iconPathLayout->addWidget(browseIconButton);
    contentLayout->addLayout(iconPathLayout);

    for (QWidget *widget : {(QWidget *)iconPathLabel, (QWidget *)iconPathEdit, (QWidget *)browseIconButton}) {
        widget->hide();
        retainSizeWhenHidden(widget);
    }

    contentLayout->addSpacing(10);

    saveButton = new QPushButton(tr("Save"), content);
    saveButton->setObjectName("saveAppButton");
    saveButton->setMinimumHeight(40);
    saveButton->setEnabled(false);
    contentLayout->addWidget(saveButton);

    connect(browseIconButton, &QPushButton::clicked, this, &RememberApplicationWidget::onBrowseIconClicked);
    connect(iconPathEdit, &QLineEdit::textChanged, this, &RememberApplicationWidget::validate);
    connect(programPath, &QLineEdit::textChanged, this, &RememberApplicationWidget::validate);
    connect(appNameCombo, &QComboBox::currentTextChanged, this, &RememberApplicationWidget::validate);
    connect(appNameCombo, &QComboBox::currentTextChanged, this, &RememberApplicationWidget::onNameChanged);
    connect(saveButton, &QPushButton::clicked, this, &RememberApplicationWidget::save);

    onNameChanged(appNameCombo->currentText());
    validate();
}

QString RememberApplicationWidget::applicationName() const
{
    return appNameCombo->currentText().trimmed();
}

void RememberApplicationWidget::setApplicationName(const QString &name)
{
    appNameCombo->setCurrentText(name);
}

bool RememberApplicationWidget::canSave() const
{
    // The saved entry replaces a supported game's detected one, path
    // included, so every entry needs an executable
    const QFileInfo program(programPath->text().trimmed());
    const QString iconPath = iconPathEdit->text().trimmed();
    return !applicationName().isEmpty()
        && !programPath->text().trimmed().isEmpty() && program.exists() && program.isFile()
        && (iconPath.isEmpty() || iconFileProblem(iconPath).isEmpty());
}

void RememberApplicationWidget::validate()
{
    const QString iconPath = iconPathEdit->text().trimmed();
    const QString problem = iconPath.isEmpty() ? QString() : iconFileProblem(iconPath);
    markField(iconPathEdit, problem);
    showIcon();
    saveButton->setEnabled(canSave());
}

void RememberApplicationWidget::showIcon()
{
    QString gameIcon;
    const QString iconPath = iconPathEdit->text().trimmed();
    QPixmap pixmap;
    if (supportedGameIcon(applicationName(), gameIcon)) {
        pixmap = QPixmap(gameIcon);
    } else if (!iconPath.isEmpty()) {
        // One that can't be used isn't passed over, as it won't be saved
        if (iconFileProblem(iconPath).isEmpty()) {
            pixmap = QPixmap(iconPath);
        }
    } else {
        const QString program = programPath->text().trimmed();
        if (QFileInfo(program).isFile()) {
            pixmap = programIcon(program).pixmap(64, 64);
        }
    }

    if (pixmap.isNull()) {
        imageLabel->clear();
    } else {
        imageLabel->setPixmap(pixmap.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}

void RememberApplicationWidget::onNameChanged(const QString &name)
{
    // An application of the user's own can have an icon of its own
    QString gameIcon;
    const bool isSupportedGame = supportedGameIcon(name.trimmed(), gameIcon);
    iconPathLabel->setVisible(!isSupportedGame);
    iconPathEdit->setVisible(!isSupportedGame);
    browseIconButton->setVisible(!isSupportedGame);
    if (isSupportedGame) {
        iconPathEdit->clear();
    }
    showIcon();
}

void RememberApplicationWidget::onBrowseIconClicked()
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

bool RememberApplicationWidget::save()
{
    if (!canSave()) {
        return false;
    }

    AppSettings::RememberedApplication application;
    application.name = applicationName();
    application.executablePath = QDir::toNativeSeparators(QFileInfo(programPath->text().trimmed()).absoluteFilePath());
    application.parameters = options->parameters();
    application.shuntCount = options->shuntCount();
    application.extendedRedir = options->extendedRedir();
    application.noSpawning = options->noSpawning();
    application.iconPath = iconPathEdit->text().trimmed();
    AppSettings::rememberApplication(application);

    emit saved(application.name);
    return true;
}
