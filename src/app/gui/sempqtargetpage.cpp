#include "app/gui/sempqtargetpage.h"
#include "app/gui/helpers/appsettings.h"
#include "app/gui/helpers/wizardwidgets.h"
#include "core/GameData.h"
#include "app/gui/helpers/gamedata_qt.h"
#include "sempq/SEMPQParamsBuilder.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QLabel>
#include <QPixmap>
#include <QFileInfo>
#include <QIcon>
#include <QScrollArea>
#include <QFrame>


SEMPQTargetPage::SEMPQTargetPage(QWidget *parent)
    : QWizardPage(parent), selectedComponent(nullptr), warnOnExtendedRedirChange(true)
{
    setTitle(tr("Select Target Program"));
    setSubTitle(tr("Choose the program that the SEMPQ will launch."));
    setPixmap(
            QWizard::LogoPixmap,
            QPixmap(":/icons/blizzard/bnet.png").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation)
    );

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(15);

    tabWidget = new QTabWidget(this);
    tabWidget->setObjectName("tabWidget");
    tabWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    QWidget *supportedGamesTab = createSupportedGamesTab();

    QWidget *customRegistryTab = createCustomRegistryTab();

    QWidget *customTargetTab = createCustomTargetTab();

    tabWidget->addTab(supportedGamesTab, tr("Supported &Games"));
    tabWidget->addTab(customRegistryTab, tr("Custom &Registry"));
    tabWidget->addTab(customTargetTab,   tr("Custom &Target"));

    mainLayout->addWidget(tabWidget);

    // Only now, as the handlers use widgets of every tab
    connect(tabWidget, &QTabWidget::currentChanged, this, &SEMPQTargetPage::onTabChanged);
    // Only the custom registry's: a custom target has no game's default to warn about changing
    connect(customRegOptions, &PatchOptionsWidget::extendedRedirToggled, this, &SEMPQTargetPage::onExtendedRedirChanged);

    connect(gameList, &QListWidget::currentRowChanged, this, &SEMPQTargetPage::saveSettings);
    connect(tabWidget, &QTabWidget::currentChanged, this, &SEMPQTargetPage::saveSettings);
    connect(customRegKeyEdit, &QLineEdit::textChanged, this, &SEMPQTargetPage::saveSettings);
    connect(customRegValueEdit, &QLineEdit::textChanged, this, &SEMPQTargetPage::saveSettings);
    connect(customRegExeEdit, &QLineEdit::textChanged, this, &SEMPQTargetPage::saveSettings);
    connect(customRegTargetFileEdit, &QLineEdit::textChanged, this, &SEMPQTargetPage::saveSettings);
    connect(customRegIsFullPathCheckbox, &QCheckBox::toggled, this, &SEMPQTargetPage::saveSettings);
    connect(customRegOptions, &PatchOptionsWidget::changed, this, &SEMPQTargetPage::saveSettings);
    connect(customPathEdit, &QLineEdit::textChanged, this, &SEMPQTargetPage::saveSettings);
    connect(customTargetOptions, &PatchOptionsWidget::changed, this, &SEMPQTargetPage::saveSettings);

    updateCustomRegistryPlaceholders();
}

// The tab for a program the SEMPQ finds by its path
QWidget *SEMPQTargetPage::createCustomTargetTab()
{
    QWidget *customTargetTab = new QWidget();
    QVBoxLayout *customTargetTabLayout = new QVBoxLayout(customTargetTab);
    customTargetTabLayout->setContentsMargins(0, 0, 0, 0);

    QScrollArea *customTargetScrollArea = new QScrollArea(customTargetTab);
    customTargetScrollArea->setWidgetResizable(true);
    customTargetScrollArea->setFrameShape(QFrame::NoFrame);
    customTargetScrollArea->setStyleSheet("QScrollArea { background-color: white; }");

    QWidget *customTargetContentWidget = new QWidget();
    customTargetContentWidget->setStyleSheet("QWidget { background-color: white; }");
    QVBoxLayout *customLayout = new QVBoxLayout(customTargetContentWidget);

    QLabel *customInfoLabel = new QLabel(
        tr("Specify a custom program path. This can be used for programs not in the "
        "list in the Supported Games tab."),
        customTargetContentWidget);
    customInfoLabel->setWordWrap(true);
    customLayout->addWidget(customInfoLabel);

    customLayout->addSpacing(10);

    QWidget *warningWidget = new QWidget(customTargetContentWidget);
    warningWidget->setStyleSheet(
        "QWidget { "
        "background-color: #fff3cd; "
        "border: 1px solid #ffc107; "
        "border-radius: 4px; "
        "}");
    QHBoxLayout *warningLayout = new QHBoxLayout(warningWidget);
    warningLayout->setContentsMargins(10, 10, 10, 10);
    warningLayout->setSpacing(8);

    QLabel *warningIcon = new QLabel(warningWidget);
    warningIcon->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(16, 16));
    warningIcon->setAlignment(Qt::AlignTop);
    warningIcon->setStyleSheet("QLabel { background-color: transparent; border: none; }");
    warningIcon->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    warningLayout->addWidget(warningIcon);

    warningLabel = new QLabel(
        tr("<b>Warning:</b> When using a custom path, the exact path you specify "
        "must exist on all computers where the SEMPQ will be run. For better "
        "portability, use the Supported Games tab instead."),
        warningWidget);
    warningLabel->setWordWrap(true);
    warningLabel->setStyleSheet("QLabel { color: #856404; background-color: transparent; border: none; }");
    warningLayout->addWidget(warningLabel, 1);

    customLayout->addWidget(warningWidget);

    customLayout->addSpacing(10);

    QLabel *targetLabel = new QLabel(tr("Target Program Path:"), customTargetContentWidget);
    customLayout->addWidget(targetLabel);

    QHBoxLayout *targetLayout = new QHBoxLayout();
    customPathEdit = new QLineEdit(customTargetContentWidget);
    customPathEdit->setObjectName("customPathEdit");
    connect(customPathEdit, &QLineEdit::textChanged, this, &SEMPQTargetPage::onCustomPathChanged);

    browseButton = new QPushButton(tr("Bro&wse..."), customTargetContentWidget);
    connect(browseButton, &QPushButton::clicked, this, &SEMPQTargetPage::onBrowseClicked);

    targetLayout->addWidget(customPathEdit);
    targetLayout->addWidget(browseButton);
    customLayout->addLayout(targetLayout);

    customLayout->addSpacing(10);

    customTargetOptions = new PatchOptionsWidget(customTargetContentWidget);
    customTargetOptions->setObjectName("customTargetOptions");
    customLayout->addWidget(customTargetOptions);

    customLayout->addStretch();

    customTargetScrollArea->setWidget(customTargetContentWidget);
    customTargetTabLayout->addWidget(customTargetScrollArea);
    return customTargetTab;
}

// The tab for a program the SEMPQ finds through a registry entry the user gives
QWidget *SEMPQTargetPage::createCustomRegistryTab()
{
    QWidget *customRegistryTab = new QWidget();
    QVBoxLayout *customRegTabLayout = new QVBoxLayout(customRegistryTab);

    QScrollArea *customRegScrollArea = new QScrollArea(customRegistryTab);
    customRegScrollArea->setWidgetResizable(true);
    customRegScrollArea->setFrameShape(QFrame::NoFrame);

    // White, as the tab is
    QPalette scrollPalette = customRegScrollArea->palette();
    scrollPalette.setColor(QPalette::Window, Qt::white);
    customRegScrollArea->setPalette(scrollPalette);
    customRegScrollArea->setAutoFillBackground(true);

    QWidget *customRegContentWidget = new QWidget();
    QVBoxLayout *customRegLayout = new QVBoxLayout(customRegContentWidget);

    QLabel *customRegInfoLabel = new QLabel(
        tr("If the game you want to target is not in the list of Supported Games, "
        "you can specify here the Windows registry data for how to find it, "
        "along with other settings. If this is correctly configured, the SEMPQ "
        "will work on any computer where the game is properly installed.<br><br>"
        "By selecting a game in the Supported Games tab, you will see below its "
        "value for each field. Use the Paste button next to the field to fill "
        "in the value from the selected game."),
        customRegContentWidget);
    customRegInfoLabel->setWordWrap(true);
    customRegLayout->addWidget(customRegInfoLabel);

    customRegLayout->addSpacing(10);

    QHBoxLayout *regKeyLabelLayout = new QHBoxLayout();
    QLabel *regKeyLabel = new QLabel(tr("Registry Key:"), customRegContentWidget);
    regKeyLabelLayout->addWidget(regKeyLabel);

    QLabel *regKeyHelp = createHelpLabel(
        tr("<b>Registry Key</b><br><br>"
        "The Windows registry path where the game stores its installation information.<br><br>"
        "<b>Example:</b> SOFTWARE\\Blizzard Entertainment\\StarCraft<br><br>"
        "To find this, open Registry Editor (regedit.exe) and navigate to HKEY_LOCAL_MACHINE "
        "or HKEY_CURRENT_USER to find where your game stores its installation path."), customRegContentWidget);
    regKeyLabelLayout->addWidget(regKeyHelp);
    regKeyLabelLayout->addStretch();
    customRegLayout->addLayout(regKeyLabelLayout);

    QHBoxLayout *regKeyInputLayout = new QHBoxLayout();
    customRegKeyEdit = new QLineEdit(customRegContentWidget);
    connect(customRegKeyEdit, &QLineEdit::textChanged, this, &SEMPQTargetPage::onCustomRegistryChanged);
    regKeyInputLayout->addWidget(customRegKeyEdit);

    pasteRegKeyButton = new QPushButton(customRegContentWidget);
    pasteRegKeyButton->setIcon(QIcon(":/icons/paste.svg"));
    pasteRegKeyButton->setMaximumWidth(30);
    pasteRegKeyButton->setToolTip(tr("Copy value from selected game"));
    connect(pasteRegKeyButton, &QPushButton::clicked, this, &SEMPQTargetPage::onPasteRegKeyClicked);
    regKeyInputLayout->addWidget(pasteRegKeyButton);

    customRegLayout->addLayout(regKeyInputLayout);

    customRegLayout->addSpacing(5);

    QHBoxLayout *regValueLabelLayout = new QHBoxLayout();
    QLabel *regValueLabel = new QLabel(tr("Registry Value Name:"), customRegContentWidget);
    regValueLabelLayout->addWidget(regValueLabel);

    QLabel *regValueHelp = createHelpLabel(
        tr("<b>Registry Value Name</b><br><br>"
        "The name of the registry value that contains the game's installation path.<br><br>"
        "<b>Common examples:</b>"
        "<ul>"
        "<li>InstallPath</li>"
        "<li>Directory</li>"
        "<li>DiabloInstall</li></ul>"
        "Look in the registry key you specified above to find the exact value name."), customRegContentWidget);
    regValueLabelLayout->addWidget(regValueHelp);
    regValueLabelLayout->addStretch();
    customRegLayout->addLayout(regValueLabelLayout);

    QHBoxLayout *regValueInputLayout = new QHBoxLayout();
    customRegValueEdit = new QLineEdit(customRegContentWidget);
    connect(customRegValueEdit, &QLineEdit::textChanged, this, &SEMPQTargetPage::onCustomRegistryChanged);
    regValueInputLayout->addWidget(customRegValueEdit);

    pasteRegValueButton = new QPushButton(customRegContentWidget);
    pasteRegValueButton->setIcon(QIcon(":/icons/paste.svg"));
    pasteRegValueButton->setMaximumWidth(30);
    pasteRegValueButton->setToolTip(tr("Copy value from selected game"));
    connect(pasteRegValueButton, &QPushButton::clicked, this, &SEMPQTargetPage::onPasteRegValueClicked);
    regValueInputLayout->addWidget(pasteRegValueButton);

    customRegLayout->addLayout(regValueInputLayout);

    customRegLayout->addSpacing(5);

    QHBoxLayout *exeFileLabelLayout = new QHBoxLayout();
    QLabel *exeFileLabel = new QLabel(tr("Executable file name:"), customRegContentWidget);
    exeFileLabelLayout->addWidget(exeFileLabel);

    QLabel *exeFileHelp = createHelpLabel(
        tr("<b>Executable file name</b><br><br>"
        "The name of the game's executable file that will be launched.<br><br>"
        "<b>Example:</b> StarCraft.exe<br><br>"
        "This file will be combined with the path from the registry to create the full "
        "path to the game executable. Make sure to include the .exe extension.<br><br>"
        "<b>Note:</b> This field is unused when 'Registry value contains full path to "
        "executable' is checked."), customRegContentWidget);
    exeFileLabelLayout->addWidget(exeFileHelp);
    exeFileLabelLayout->addStretch();
    customRegLayout->addLayout(exeFileLabelLayout);

    QHBoxLayout *exeFileInputLayout = new QHBoxLayout();
    customRegExeEdit = new QLineEdit(customRegContentWidget);
    customRegExeEdit->setObjectName("customRegExeEdit");
    connect(customRegExeEdit, &QLineEdit::textChanged, this, &SEMPQTargetPage::onCustomRegistryChanged);
    exeFileInputLayout->addWidget(customRegExeEdit);

    pasteExeFileButton = new QPushButton(customRegContentWidget);
    pasteExeFileButton->setIcon(QIcon(":/icons/paste.svg"));
    pasteExeFileButton->setMaximumWidth(30);
    pasteExeFileButton->setToolTip(tr("Copy value from selected game"));
    connect(pasteExeFileButton, &QPushButton::clicked, this, &SEMPQTargetPage::onPasteExeFileClicked);
    exeFileInputLayout->addWidget(pasteExeFileButton);

    customRegLayout->addLayout(exeFileInputLayout);
    customRegLayout->addSpacing(5);

    QHBoxLayout *targetFileLabelLayout = new QHBoxLayout();
    QLabel *targetFileLabel = new QLabel(tr("Target file name:"), customRegContentWidget);
    targetFileLabelLayout->addWidget(targetFileLabel);

    QLabel *targetFileHelp = createHelpLabel(
        tr("<b>Target file name</b><br><br>"
        "The file that MPQDraft will inject into and patch.<br><br>"
        "<b>Most common case:</b> This is the same as the Executable file name. "
        "For example, if the executable is 'StarCraft.exe', the target is also 'StarCraft.exe'.<br><br>"
        "<b>Special case:</b> Some games use a launcher that starts a different executable. "
        "For example, Diablo II has 'Diablo II.exe' (launcher) and 'Game.exe' (actual game). "
        "In such cases, the Executable Filename is 'Diablo II.exe' and the Target File Name is 'Game.exe'.<br><br>"
        "<b>Note:</b> This field is unused when 'Registry value contains full path to executable' is checked."), customRegContentWidget);
    targetFileLabelLayout->addWidget(targetFileHelp);
    targetFileLabelLayout->addStretch();
    customRegLayout->addLayout(targetFileLabelLayout);

    QHBoxLayout *targetFileInputLayout = new QHBoxLayout();
    customRegTargetFileEdit = new QLineEdit(customRegContentWidget);
    customRegTargetFileEdit->setObjectName("customRegTargetFileEdit");
    connect(customRegTargetFileEdit, &QLineEdit::textChanged, this, &SEMPQTargetPage::onCustomRegistryChanged);
    targetFileInputLayout->addWidget(customRegTargetFileEdit);

    pasteTargetFileButton = new QPushButton(customRegContentWidget);
    pasteTargetFileButton->setIcon(QIcon(":/icons/paste.svg"));
    pasteTargetFileButton->setMaximumWidth(30);
    pasteTargetFileButton->setToolTip(tr("Copy value from selected game"));
    connect(pasteTargetFileButton, &QPushButton::clicked, this, &SEMPQTargetPage::onPasteTargetFileClicked);
    targetFileInputLayout->addWidget(pasteTargetFileButton);

    customRegLayout->addLayout(targetFileInputLayout);

    customRegLayout->addSpacing(10);

    QHBoxLayout *isFullPathLayout = new QHBoxLayout();
    customRegIsFullPathCheckbox = new QCheckBox(
        tr("Registry value contains full path to executable"),
        customRegContentWidget);
    customRegIsFullPathCheckbox->setObjectName("customRegIsFullPathCheckbox");
    connect(customRegIsFullPathCheckbox, &QCheckBox::toggled, this, &SEMPQTargetPage::onIsFullPathChanged);
    isFullPathLayout->addWidget(customRegIsFullPathCheckbox);

    QLabel *isFullPathHelp = createHelpLabel(
        tr("<b>Registry Value Contains Full Path</b><br><br>"
        "Controls how the registry value is interpreted when the SEMPQ runs on the end user's machine.<br><br>"
        "<b>Unchecked (default):</b> The registry value contains only the installation directory. "
        "The Executable File Name and Target File Name will be appended to this directory path.<br><br>"
        "<b>Example:</b> If the registry contains 'C:\\Program Files\\StarCraft' and the Executable File Name "
        "is 'StarCraft.exe', the final path will be 'C:\\Program Files\\StarCraft\\StarCraft.exe'.<br><br>"
        "<b>Checked:</b> The registry value already contains the complete path to the executable file. "
        "The Executable File Name and Target File Name fields are ignored.<br><br>"
        "<b>Example:</b> If the registry contains 'C:\\Program Files\\StarCraft\\StarCraft.exe', "
        "this path will be used directly.<br><br>"
        "Most games store only the directory path, so leave this unchecked unless you've verified "
        "that the registry value includes the .exe filename."), customRegContentWidget);
    isFullPathLayout->addWidget(isFullPathHelp);

    isFullPathRefLabel = new QLabel(customRegContentWidget);
    isFullPathRefLabel->setStyleSheet("QLabel { color: #808080; }");
    isFullPathLayout->addWidget(isFullPathRefLabel);

    isFullPathLayout->addStretch();
    customRegLayout->addLayout(isFullPathLayout);

    customRegLayout->addSpacing(10);

    customRegOptions = new PatchOptionsWidget(customRegContentWidget);
    customRegOptions->setObjectName("customRegOptions");
    customRegLayout->addWidget(customRegOptions);

    customRegLayout->addStretch();

    customRegScrollArea->setWidget(customRegContentWidget);
    customRegTabLayout->addWidget(customRegScrollArea);
    return customRegistryTab;
}

// The tab of the supported games, which a SEMPQ finds through the registry
QWidget *SEMPQTargetPage::createSupportedGamesTab()
{
    QWidget *supportedGamesTab = new QWidget();
    QVBoxLayout *gamesLayout = new QVBoxLayout(supportedGamesTab);

    QLabel *gamesInfoLabel = new QLabel(
        tr("Select a supported game from the list below. The SEMPQ will automatically "
        "locate the game on the user's computer using the Windows registry, making "
        "it portable across different machines."),
        supportedGamesTab);
    gamesInfoLabel->setWordWrap(true);
    gamesLayout->addWidget(gamesInfoLabel);

    gamesLayout->addSpacing(10);

    gameList = new QListWidget(supportedGamesTab);
    gameList->setObjectName("gameList");
    gameList->setIconSize(QSize(32, 32));
    connect(gameList, &QListWidget::currentItemChanged, this, &SEMPQTargetPage::onGameSelectionChanged);

    // The table never changes, so the pointers kept in the items stay valid
    for (const SupportedGame& game : getSupportedGames()) {
        for (const GameComponent& component : game.components) {
            QListWidgetItem *item = new QListWidgetItem(gameList);

            QString displayText;
            if (game.components.size() == 1) {
                displayText = getGameName(game);
            } else {
                displayText = QString("%1 - %2").arg(getGameName(game), getComponentName(component));
            }
            item->setText(displayText);

            QIcon icon(getIconPath(component));
            item->setIcon(icon);

            item->setData(Qt::UserRole, QVariant::fromValue((void*)&component));
        }
    }

    gamesLayout->addWidget(gameList);
    return supportedGamesTab;
}

SEMPQTargetSettings SEMPQTargetPage::getTargetSettings() const
{
    SEMPQTargetSettings settings;

    settings.parameters = getParameters().toStdString();

    const Tab tab = currentTab();
    if (tab == SupportedGamesTab) {
        settings.mode = SEMPQTargetMode::SupportedGame;
        settings.component = selectedComponent;
        settings.extendedRedir = defaultExtendedRedir(selectedComponent);
        if (selectedComponent) {
            settings.noSpawning = (selectedComponent->flags & MPQD_NO_SPAWNING) != 0;
            settings.shuntCount = selectedComponent->shuntCount;
        }

    } else if (tab == CustomRegistryTab) {
        settings.mode = SEMPQTargetMode::CustomRegistry;
        settings.registryKey     = customRegKeyEdit  ->text().trimmed().toStdString();
        settings.registryValue   = customRegValueEdit->text().trimmed().toStdString();
        settings.valueIsFullPath = customRegIsFullPathCheckbox->isChecked();
        // With the program's full path in the registry, the file names are disabled, and the stub doesn't use them
        if (!settings.valueIsFullPath) {
            settings.spawnFileName  = customRegExeEdit       ->text().trimmed().toStdString();
            settings.targetFileName = customRegTargetFileEdit->text().trimmed().toStdString();
        }
        settings.shuntCount    = customRegOptions->shuntCount();
        settings.extendedRedir = customRegOptions->extendedRedir();
        settings.noSpawning    = customRegOptions->noSpawning();

    } else {
        settings.mode = SEMPQTargetMode::CustomTarget;
        settings.programPath   = customPathEdit                   ->text().toStdString();
        settings.shuntCount    = customTargetOptions              ->shuntCount();
        settings.extendedRedir = customTargetOptions              ->extendedRedir();
        settings.noSpawning    = customTargetOptions              ->noSpawning();
    }

    return settings;
}

SEMPQTargetPage::Tab SEMPQTargetPage::currentTab() const
{
    return static_cast<Tab>(tabWidget->currentIndex());
}

QString SEMPQTargetPage::getParameters() const
{
    switch (currentTab()) {
    case CustomRegistryTab:
        return customRegOptions->parameters();
    case CustomTargetTab:
        return customTargetOptions->parameters();
    case SupportedGamesTab:
        break;
    }
    return QString();
}

void SEMPQTargetPage::onGameSelectionChanged(QListWidgetItem *current, QListWidgetItem *previous)
{
    Q_UNUSED(previous);

    if (!current) {
        selectedComponent = nullptr;
        return;
    }

    void* ptr = current->data(Qt::UserRole).value<void*>();
    selectedComponent = static_cast<const GameComponent*>(ptr);

    // The Custom Registry tab starts from the selected game's settings
    updateExtendedRedirCheckbox();
    customRegOptions->setShuntCount(selectedComponent->shuntCount);

    updateCustomRegistryPlaceholders();

    emit completeChanged();
}

void SEMPQTargetPage::onBrowseClicked()
{
    QString startDir = AppSettings::lastFolder(AppSettings::Folder::SEMPQCustomTarget);

    QString fileName = QFileDialog::getOpenFileName(
        this,
        tr("Select Target Program"),
        startDir,
        tr("Executable Files (*.exe);;All Files (*.*)")
    );

    if (!fileName.isEmpty()) {
        customPathEdit->setText(fileName);
        AppSettings::setLastFolderOf(AppSettings::Folder::SEMPQCustomTarget, fileName);
        customTargetOptions->setFocus();
    }
}

void SEMPQTargetPage::onCustomPathChanged()
{
    validateCustomPath();
    emit completeChanged();
}

void SEMPQTargetPage::onCustomRegistryChanged()
{
    emit completeChanged();
}

void SEMPQTargetPage::onTabChanged(int index)
{
    if (index == CustomRegistryTab) {
        clearWhitespaceOnlyFields();
        updateCustomRegistryPlaceholders();
    }

    emit completeChanged();
}

void SEMPQTargetPage::validateCustomPath()
{
    QString path = customPathEdit->text();

    // The program needn't be there, nor the path be absolute, as it's for the
    // player's computer. An absolute path that's there has to be a file.
    QFileInfo fileInfo(path);
    markField(customPathEdit, fileInfo.isAbsolute() && fileInfo.exists() ? fileProblem(path) : QString());
}

// Called when the selected game changes. The Custom Registry tab is based on the
// selected game, so its checkbox takes that game's default. The Custom Target tab
// isn't, so it keeps whatever the user chose.
void SEMPQTargetPage::updateExtendedRedirCheckbox()
{
    // Not a change of the user's, so nothing to warn about
    warnOnExtendedRedirChange = false;
    customRegOptions->setExtendedRedir(defaultExtendedRedir(selectedComponent));

    warnOnExtendedRedirChange = true;
}

void SEMPQTargetPage::onExtendedRedirChanged(bool checked)
{
    if (!warnOnExtendedRedirChange) {
        return;
    }

    // Only warn about changing a game's own default: on the Custom Registry tab,
    // which is based on the selected game. A custom target has no default to keep.
    if (currentTab() != CustomRegistryTab || !selectedComponent) {
        return;
    }

    QMessageBox msgBox(this);
    msgBox.setIcon(QMessageBox::Question);
    msgBox.setWindowTitle(tr("Extended File Redirection"));
    msgBox.setText(tr("It is highly recommended that you do not change 'Use extended file redirection' "
                   "unless you are completely sure what you are doing. Do you wish to continue?"));
    msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    msgBox.setDefaultButton(QMessageBox::No);
    int result = msgBox.exec();

    warnOnExtendedRedirChange = false;
    if (result != QMessageBox::Yes) {
        // Put back, which is saved as any other change, and warned about the next time too
        customRegOptions->setExtendedRedir(!checked);
        warnOnExtendedRedirChange = true;
    }
}

void SEMPQTargetPage::onIsFullPathChanged(bool checked)
{
    Q_UNUSED(checked);

    bool isFullPath = customRegIsFullPathCheckbox->isChecked();

    customRegExeEdit       ->setEnabled(!isFullPath);
    customRegTargetFileEdit->setEnabled(!isFullPath);
    pasteExeFileButton     ->setEnabled(!isFullPath);
    pasteTargetFileButton  ->setEnabled(!isFullPath);

    emit completeChanged();
}

bool SEMPQTargetPage::isComplete() const
{
    const Tab tab = currentTab();

    if (tab == SupportedGamesTab) {
        return selectedComponent != nullptr;
    } else if (tab == CustomRegistryTab) {
        bool hasKeyAndValue = !customRegKeyEdit  ->text().trimmed().isEmpty() &&
                              !customRegValueEdit->text().trimmed().isEmpty();

        // The file names are only needed if the value is the folder
        if (customRegIsFullPathCheckbox->isChecked()) {
            return hasKeyAndValue;
        } else {
            return hasKeyAndValue &&
                   !customRegExeEdit       ->text().trimmed().isEmpty() &&
                   !customRegTargetFileEdit->text().trimmed().isEmpty();
        }
    } else {
        return !customPathEdit->text().trimmed().isEmpty();
    }
}

void SEMPQTargetPage::initializePage()
{
    loadSettings();
    QWizardPage::initializePage();
}

void SEMPQTargetPage::cleanupPage()
{
    QWizardPage::cleanupPage();
}

const GameComponent* SEMPQTargetPage::getReferenceComponent() const
{
    if (selectedComponent) {
        return selectedComponent;
    }

    // With none selected, the first game is the example
    const std::vector<SupportedGame>& games = getSupportedGames();
    if (!games.empty() && !games[0].components.empty()) {
        return &games[0].components[0];
    }

    return nullptr;
}

void SEMPQTargetPage::clearWhitespaceOnlyFields()
{
    for (QLineEdit *field : {customRegKeyEdit, customRegValueEdit, customRegExeEdit, customRegTargetFileEdit}) {
        if (field->text().trimmed().isEmpty()) {
            field->clear();
        }
    }
}

void SEMPQTargetPage::saveSettings()
{
    AppSettings::SEMPQTargetPage page;
    page.currentTab = tabWidget->currentIndex();
    // The selected game, if any; without one, the one before is kept
    if (selectedComponent) {
        page.selectedGame = gameList->currentItem()->text();
    }

    page.customRegKey           = customRegKeyEdit              ->text();
    page.customRegValue         = customRegValueEdit            ->text();
    page.customRegExe           = customRegExeEdit              ->text();
    page.customRegTargetFile    = customRegTargetFileEdit       ->text();
    page.customRegShuntCount    = customRegOptions              ->shuntCount();
    page.customRegIsFullPath    = customRegIsFullPathCheckbox   ->isChecked();
    page.customRegNoSpawning    = customRegOptions              ->noSpawning();
    page.customRegParameters    = customRegOptions              ->parameters();
    page.customRegExtendedRedir = customRegOptions              ->extendedRedir();

    page.customTargetPath          = customPathEdit                   ->text();
    page.customTargetShuntCount    = customTargetOptions              ->shuntCount();
    page.customTargetNoSpawning    = customTargetOptions              ->noSpawning();
    page.customTargetParameters    = customTargetOptions              ->parameters();
    page.customTargetExtendedRedir = customTargetOptions              ->extendedRedir();
    AppSettings::setSEMPQTargetPage(page);
}

void SEMPQTargetPage::loadSettings()
{
    const AppSettings::SEMPQTargetPage page = AppSettings::sempqTargetPage();

    const std::initializer_list<QObject*> widgets = {
        tabWidget, gameList,
        customRegKeyEdit, customRegValueEdit, customRegExeEdit, customRegTargetFileEdit,
        customRegIsFullPathCheckbox, customRegOptions,
        customPathEdit, customTargetOptions
    };
    for (QObject *widget : widgets) {
        widget->blockSignals(true);
    }

    tabWidget->setCurrentIndex(page.currentTab);

    // Selecting the game sets these to its own, so they're put back afterwards
    const int savedCustomRegShuntCount = page.customRegShuntCount;
    const bool savedCustomRegExtendedRedir = page.customRegExtendedRedir;
    const bool savedCustomTargetExtendedRedir = page.customTargetExtendedRedir;

    const QString selectedGame = page.selectedGame;
    if (!selectedGame.isEmpty()) {
        for (int i = 0; i < gameList->count(); ++i) {
            if (gameList->item(i)->text() == selectedGame) {
                gameList->setCurrentRow(i);
                break;
            }
        }
    }

    customRegKeyEdit              ->setText   (page.customRegKey);
    customRegValueEdit            ->setText   (page.customRegValue);
    customRegExeEdit              ->setText   (page.customRegExe);
    customRegTargetFileEdit       ->setText   (page.customRegTargetFile);
    customRegIsFullPathCheckbox   ->setChecked(page.customRegIsFullPath);
    customRegOptions              ->setNoSpawning(page.customRegNoSpawning);
    customRegOptions              ->setParameters(page.customRegParameters);

    customPathEdit                   ->setText   (page.customTargetPath);
    customTargetOptions              ->setShuntCount(page.customTargetShuntCount);
    customTargetOptions              ->setNoSpawning(page.customTargetNoSpawning);
    customTargetOptions              ->setParameters(page.customTargetParameters);

    for (QObject *widget : widgets) {
        widget->blockSignals(false);
    }

    // The signals that would have done this were blocked
    if (gameList->currentItem()) {
        onGameSelectionChanged(gameList->currentItem(), nullptr);
    }

    if (currentTab() == CustomRegistryTab) {
        onCustomRegistryChanged();
    } else if (currentTab() == CustomTargetTab) {
        onCustomPathChanged();
    }
    onTabChanged(currentTab());

    // With signals blocked, as it's not the user's change to warn about
    {
        const QSignalBlocker blockRegistry(customRegOptions), blockTarget(customTargetOptions);
        customRegOptions->setShuntCount(savedCustomRegShuntCount);
        customRegOptions->setExtendedRedir(savedCustomRegExtendedRedir);
        customTargetOptions->setExtendedRedir(savedCustomTargetExtendedRedir);
    }

    onIsFullPathChanged(0);

    // The updates above can have saved the page while these three still had the game's defaults
    saveSettings();
}

void SEMPQTargetPage::updateCustomRegistryPlaceholders()
{
    const GameComponent* refComp = getReferenceComponent();
    if (!refComp) {
        return;
    }

    // The game that has this component, for its registry entry
    const SupportedGame* refGame = gameOf(refComp);
    if (!refGame) {
        return;
    }

    QString displayName;
    if (refGame->components.size() == 1) {
        displayName = getGameName(*refGame);
    } else {
        displayName = getComponentName(*refComp);
    }

    customRegKeyEdit  ->setPlaceholderText(QString("%1: %2").arg(displayName, getRegistryKey(*refGame)));
    customRegValueEdit->setPlaceholderText(QString("%1: %2").arg(displayName, getRegistryValue(*refGame)));
    customRegExeEdit  ->setPlaceholderText(QString("%1: %2").arg(displayName, getFileName(*refComp)));

    customRegTargetFileEdit->setPlaceholderText(QString("%1: %2").arg(displayName, getTargetFileName(*refComp)));

    pasteRegKeyButton    ->setToolTip(tr("Copy value from %1").arg(displayName));
    pasteRegValueButton  ->setToolTip(tr("Copy value from %1").arg(displayName));
    pasteExeFileButton   ->setToolTip(tr("Copy value from %1").arg(displayName));
    pasteTargetFileButton->setToolTip(tr("Copy value from %1").arg(displayName));

    // The games' registry values are folders, never the program
    isFullPathRefLabel->setText(tr("%1: No").arg(displayName));

    customRegOptions->showReference(displayName, (int)refComp->shuntCount, (refComp->flags & MPQD_NO_SPAWNING) != 0, refComp->extendedRedir);
}

void SEMPQTargetPage::onPasteRegKeyClicked()
{
    const GameComponent* refComp = getReferenceComponent();
    if (!refComp) return;

    if (const SupportedGame* game = gameOf(refComp)) {
        customRegKeyEdit->setText(getRegistryKey(*game));
    }
}

void SEMPQTargetPage::onPasteRegValueClicked()
{
    const GameComponent* refComp = getReferenceComponent();
    if (!refComp) return;

    if (const SupportedGame* game = gameOf(refComp)) {
        customRegValueEdit->setText(getRegistryValue(*game));
    }
}

void SEMPQTargetPage::onPasteExeFileClicked()
{
    const GameComponent* refComp = getReferenceComponent();
    if (!refComp) return;

    customRegExeEdit->setText(getFileName(*refComp));
}

void SEMPQTargetPage::onPasteTargetFileClicked()
{
    const GameComponent* refComp = getReferenceComponent();
    if (!refComp) return;

    customRegTargetFileEdit->setText(getTargetFileName(*refComp));
}
