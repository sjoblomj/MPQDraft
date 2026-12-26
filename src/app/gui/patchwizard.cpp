#include "app/gui/patchwizard.h"
#include "app/gui/helpers/appsettings.h"
#include "app/gui/helpers/pluginmessages.h"
#include "app/gui/helpers/quicklaunchwidget.h"
#include "app/gui/helpers/quicklaunchicon.h"
#include "app/gui/helpers/wizardwidgets.h"
#include "app/gui/pluginpage.h"
#include "app/gui/quicklaunchdialog.h"
#include "app/gui/rememberapplicationdialog.h"
#include "core/PatcherLimits.h"
#include "core/GameData.h"
#include "core/GameDetection.h"
#include "core/PluginLoader.h"
#include "core/PatchLimits.h"
#include "core/LaunchPaths.h"
#include "core/GameReports.h"
#include "app/gui/helpers/gamedata_qt.h"
#include "app/gui/helpers/ansitext.h"
#include "app/gui/helpers/mpqfiles.h"
#include "app/gui/helpers/samepath.h"
#include "app/gui/helpers/pathlabel.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QLabel>
#include <QPixmap>
#include <QFileInfo>
#include <QDir>
#include <QIcon>
#include <QScrollArea>
#include <QFrame>
#include <QListWidget>
#include <QTreeWidget>
#include <QDropEvent>
#include <QStyle>
#include <QHeaderView>
#include <functional>
#include <QDebug>
#include <QComboBox>
#include <QScrollBar>
#include <QMenu>
#include <QEventLoop>
#include <QThread>
#include <atomic>
#include <memory>

#include "core/GameLauncher.h"
#include "app/EmbeddedBinaries.h"
#include "core/PluginManager.h"

//=============================================================================
// Page 0: Introduction
//=============================================================================
PatchIntroPage::PatchIntroPage(QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("Welcome to MPQDraft Patch Wizard"));
    setSubTitle(tr("Load custom MPQ archives with game data, or use plugins to add new features."));
    setPixmap(
            QWizard::LogoPixmap,
            QPixmap(":/icons/mpqdraft.svg").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation)
    );

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    QLabel *introLabel = new QLabel(
        tr("<p>Follow these steps to patch a game executable with custom MPQ archives (allowing you "
        "to change game assets), and plugins (allowing you to change game behavior).</p>"

        "<p><b>What are MPQs?</b><br>"
        "MPQs are archives containing game data such as graphics, sounds and other resources. "
        "They were used extensively by Blizzard Entertainment, but also Sierra OnLine's "
        "Lords of Magic.</p>"

        "<p><b>What is MPQDraft?</b><br>"
        "MPQDraft allows you to modify games by loading custom MPQ files and plugins "
        "without permanently modifying the game installation.</p>"

        "<p><b>What you can do:</b></p>"
        "<ul>"
        "<li>Load custom graphics, sounds, and other game data from MPQ files provided by you.</li>"
        "<li>Enable plugins that add new features or modify game behavior.</li>"
        "<li>Launch the game with your modifications applied temporarily.</li>"
        "</ul>"

        "<p><b>How it works:</b><br>"
        "MPQDraft intercepts the game's file access and redirects it to your custom MPQ files, "
        "allowing you to run modifications without altering the original game files.</p>"

        "<p>Click <b>Next</b> to begin selecting your target game and MPQ files.</p>")
    );
    introLabel->setWordWrap(true);
    introLabel->setTextFormat(Qt::RichText);
    introLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    QScrollArea *scrollArea = new QScrollArea(this);
    scrollArea->setWidget(introLabel);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    layout->addWidget(scrollArea, 1);

    quickLaunchWidget = new QuickLaunchWidget(this);
    layout->addWidget(quickLaunchWidget);
}

//=============================================================================
// Page 1: Target Selection
//=============================================================================
TargetSelectionPage::TargetSelectionPage(QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("Select Target Executable"));
    setSubTitle(tr("Choose the game executable to patch."));
    setPixmap(
            QWizard::LogoPixmap,
            QPixmap(":/icons/blizzard/bnet.png").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation)
    );

    QVBoxLayout *mainLayout = new QVBoxLayout(this);

    tabWidget = new QTabWidget(this);
    tabWidget->setObjectName("targetTabs");
    mainLayout->addWidget(tabWidget);

    addDetectedGamesTab();

    addCustomExecutableTab();

    connect(customTargetPathEdit, &QLineEdit::textChanged, this, &TargetSelectionPage::completeChanged);
    connect(tabWidget, &QTabWidget::currentChanged, this, &TargetSelectionPage::completeChanged);

    connect(gameList, &QListWidget::currentRowChanged, this, &TargetSelectionPage::saveSettings);
    connect(tabWidget, &QTabWidget::currentChanged, this, &TargetSelectionPage::saveSettings);
    connect(customTargetPathEdit, &QLineEdit::textChanged, this, &TargetSelectionPage::saveSettings);
    connect(customOptions, &PatchOptionsWidget::changed, this, &TargetSelectionPage::saveSettings);
}

// The tab for a program picked by its path
void TargetSelectionPage::addCustomExecutableTab()
{
    QWidget *customExeTab = new QWidget(tabWidget);
    QVBoxLayout *customTabLayout = new QVBoxLayout(customExeTab);
    customTabLayout->setContentsMargins(0, 0, 0, 0);

    QScrollArea *customScrollArea = new QScrollArea(customExeTab);
    customScrollArea->setWidgetResizable(true);
    customScrollArea->setFrameShape(QFrame::NoFrame);
    customScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    // White, as the tab is
    QPalette scrollPalette = customScrollArea->palette();
    scrollPalette.setColor(QPalette::Window, Qt::white);
    customScrollArea->setPalette(scrollPalette);
    customScrollArea->setAutoFillBackground(true);

    customTabLayout->addWidget(customScrollArea);

    QWidget *customScrollWidget = new QWidget();
    customScrollArea->setWidget(customScrollWidget);
    QVBoxLayout *customLayout = new QVBoxLayout(customScrollWidget);

    QLabel *customLabel = new QLabel(
        tr("Browse for an executable and configure patching options manually."),
        customScrollWidget);
    customLabel->setWordWrap(true);
    customLayout->addWidget(customLabel);

    customLayout->addSpacing(10);

    QLabel *targetLabel = new QLabel(tr("<b>Executable Path:</b>"), customScrollWidget);
    customLayout->addWidget(targetLabel);

    QHBoxLayout *targetLayout = new QHBoxLayout();
    customTargetPathEdit = new QLineEdit(customScrollWidget);
    customTargetPathEdit->setObjectName("customTargetPathEdit");
    customTargetPathEdit->setPlaceholderText(tr("Path to game executable (e.g., StarCraft.exe)"));
    customBrowseButton = new QPushButton(tr("Bro&wse..."), customScrollWidget);
    connect(customBrowseButton, &QPushButton::clicked, this, &TargetSelectionPage::onBrowseClicked);
    connect(customTargetPathEdit, &QLineEdit::textChanged, this, &TargetSelectionPage::onTargetPathChanged);
    targetLayout->addWidget(customTargetPathEdit);
    targetLayout->addWidget(customBrowseButton);
    customLayout->addLayout(targetLayout);

    customLayout->addSpacing(15);

    addAdvancedSettings(customScrollWidget, customLayout);

    customLayout->addStretch();

    tabWidget->addTab(customExeTab, tr("Custom &Executable"));
}

// The tab of the games found on this computer, and the applications the user saved
void TargetSelectionPage::addDetectedGamesTab()
{
    QWidget *detectedGamesTab = new QWidget(tabWidget);
    QVBoxLayout *detectedLayout = new QVBoxLayout(detectedGamesTab);

    QLabel *detectedLabel = new QLabel(
        tr("The following games have been detected on your computer, based on the "
        "Windows Registry. Select a game from the list below, and MPQDraft will "
        "automatically use the correct settings."),
        detectedGamesTab);
    detectedLabel->setWordWrap(true);
    detectedLayout->addWidget(detectedLabel);

    detectedLayout->addSpacing(10);

    gameList = new QListWidget(detectedGamesTab);
    gameList->setObjectName("gameList");
    gameList->setIconSize(QSize(32, 32));
    gameList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(gameList, &QListWidget::currentItemChanged, this, &TargetSelectionPage::onGameSelectionChanged);
    connect(gameList, &QListWidget::customContextMenuRequested, this, &TargetSelectionPage::onGameListContextMenu);
    detectedLayout->addWidget(gameList);

    gamePathLabel = new PathLabel(detectedGamesTab);
    gamePathLabel->setObjectName("gamePathLabel");
    detectedLayout->addWidget(gamePathLabel);

    populateInstalledGames();

    tabWidget->addTab(detectedGamesTab, tr("Detected &Games"));
}

// The custom tab's advanced settings: parameters, extended redirection, spawning and the shunt count
void TargetSelectionPage::addAdvancedSettings(QWidget *customScrollWidget, QVBoxLayout *customLayout)
{
    QPushButton *advancedToggle = new QPushButton(tr("Advanced &Settings"), customScrollWidget);
    advancedToggle->setIcon(style()->standardIcon(QStyle::SP_ArrowRight));
    advancedToggle->setFlat(true);
    advancedToggle->setStyleSheet("QPushButton { text-align: left; font-weight: bold; }");
    advancedToggle->setCursor(Qt::PointingHandCursor);
    customLayout->addWidget(advancedToggle);

    advancedWidget = new QWidget(customScrollWidget);
    advancedWidget->setVisible(false);
    QVBoxLayout *advancedLayout = new QVBoxLayout(advancedWidget);
    advancedLayout->setContentsMargins(20, 0, 0, 0);

    QWidget *advancedWidgetPtr = advancedWidget;
    connect(advancedToggle, &QPushButton::clicked, [advancedToggle, advancedWidgetPtr, customScrollWidget]() {
        bool isVisible = advancedWidgetPtr->isVisible();
        advancedWidgetPtr->setVisible(!isVisible);
        advancedToggle->setIcon(customScrollWidget->style()->standardIcon(
            isVisible ? QStyle::SP_ArrowRight : QStyle::SP_ArrowDown));
    });

    addGameDefaults(advancedWidget, advancedLayout);

    customOptions = new PatchOptionsWidget(advancedWidget);
    customOptions->setObjectName("customOptions");
    advancedLayout->addWidget(customOptions);
    connect(customOptions, &PatchOptionsWidget::changed, this, &TargetSelectionPage::onCustomOptionsChanged);

    customLayout->addWidget(advancedWidget);
    customLayout->addSpacing(15);
}

// A dropdown of None and the supported games, at the top of the advanced settings
void TargetSelectionPage::addGameDefaults(QWidget *parent, QVBoxLayout *layout)
{
    QHBoxLayout *row = new QHBoxLayout();
    QLabel *label = new QLabel(tr("Use &defaults of:"), parent);
    customDefaultsCombo = new QComboBox(parent);
    customDefaultsCombo->setObjectName("customDefaultsCombo");
    label->setBuddy(customDefaultsCombo);

    // None has a blank icon, so the names stay in line
    QPixmap blank(customDefaultsCombo->iconSize());
    blank.fill(Qt::transparent);
    customDefaultsCombo->addItem(QIcon(blank), tr("None"));
    defaultsComponents.push_back(nullptr);
    for (const SupportedGame &game : getSupportedGames()) {
        for (const GameComponent &component : game.components) {
            customDefaultsCombo->addItem(QIcon(getIconPath(component)), componentDisplayName(game, component));
            defaultsComponents.push_back(&component);
        }
    }
    connect(customDefaultsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &TargetSelectionPage::onGameDefaultsChosen);

    QLabel *help = createHelpLabel(
        tr("<b>Defaults</b><br><br>"
        "Fills in the parameters, the shunt count and the flags below with those MPQDraft uses for a "
        "supported game when it's chosen on the Detected Games tab.<br><br>"
        "Choosing None leaves them as they are, and changing one of them afterwards sets this back to None."), parent);
    help->setObjectName("customDefaultsHelp");

    row->addWidget(label);
    row->addWidget(customDefaultsCombo, 1);
    row->addWidget(help);
    layout->addLayout(row);
    layout->addSpacing(10);
}

// The options of a game's component as the Detected Games tab has them: the
// shunt count is 0, as the table's is for SEMPQs, and the parameters are those
// the game always has to be started with
static AppSettings::RememberedApplication defaultsOf(const GameComponent &component)
{
    const PatchTarget detected = supportedGameApplication(*gameOf(&component), component, std::string()).target;
    AppSettings::RememberedApplication defaults;
    defaults.parameters = QString::fromStdString(component.parameters);
    defaults.shuntCount = detected.shuntCount;
    defaults.noSpawning = (detected.flags & MPQD_NO_SPAWNING) != 0;
    defaults.extendedRedir = (detected.flags & MPQD_EXTENDED_REDIR) != 0;
    return defaults;
}

void TargetSelectionPage::onGameDefaultsChosen(int index)
{
    // None leaves the options as they are
    const GameComponent *component = index > 0 && index < (int)defaultsComponents.size() ? defaultsComponents[index] : nullptr;
    if (!component) {
        return;
    }
    const AppSettings::RememberedApplication defaults = defaultsOf(*component);
    customOptions->setParameters(defaults.parameters);
    customOptions->setShuntCount(defaults.shuntCount);
    customOptions->setNoSpawning(defaults.noSpawning);
    customOptions->setExtendedRedir(defaults.extendedRedir);
    // The setters above left the game chosen, as the options were its own only once all were set
    const QSignalBlocker block(customDefaultsCombo);
    customDefaultsCombo->setCurrentIndex(index);
}

void TargetSelectionPage::onCustomOptionsChanged()
{
    const int index = customDefaultsCombo->currentIndex();
    const GameComponent *component = index > 0 && index < (int)defaultsComponents.size() ? defaultsComponents[index] : nullptr;
    if (!component) {
        return;
    }
    const AppSettings::RememberedApplication defaults = defaultsOf(*component);
    if (customOptions->parameters() != defaults.parameters || customOptions->shuntCount() != defaults.shuntCount
            || customOptions->noSpawning() != defaults.noSpawning || customOptions->extendedRedir() != defaults.extendedRedir) {
        const QSignalBlocker block(customDefaultsCombo);
        customDefaultsCombo->setCurrentIndex(0);
    }
}

bool TargetSelectionPage::canRememberApplication() const
{
    return tabWidget->currentIndex() == CustomTab && isComplete();
}

void TargetSelectionPage::rememberApplication()
{
    if (!canRememberApplication()) {
        return;
    }
    AppSettings::RememberedApplication program = currentProgram();
    // Named as the game whose defaults are chosen, if any
    program.name = customDefaultsCombo->currentIndex() > 0 ? customDefaultsCombo->currentText() : QString();

    // Those it would replace
    QStringList listedNames;
    for (const ApplicationEntry &listed : applications) {
        listedNames << QString::fromStdString(listed.data.displayText);
    }
    RememberApplicationDialog dialog(program, listedNames, this);
    if (dialog.exec() == QDialog::Accepted) {
        AppSettings::rememberApplication(dialog.application());
        // Listed with the detected games now
        populateInstalledGames();
    }
}

bool TargetSelectionPage::isComplete() const
{
    const QFileInfo fileInfo(currentProgramPath());
    return !fileInfo.filePath().isEmpty() && fileInfo.exists() && fileInfo.isFile();
}

const ApplicationEntry *TargetSelectionPage::currentApplication() const
{
    const int row = gameList->currentRow();
    return gameList->currentItem() && row >= 0 && row < (int)applications.size() ? &applications[row] : nullptr;
}

QString TargetSelectionPage::currentProgramPath() const
{
    if (tabWidget->currentIndex() == DetectedTab) {
        const ApplicationEntry *application = currentApplication();
        return application ? QString::fromStdString(application->data.target.programPath) : QString();
    }

    // A relative path is taken from MPQDraft's own folder, as the tab checks it, and
    // passed on as a full one, as the game is started in a folder of its own.
    const QString path = customTargetPathEdit->text().trimmed();
    return path.isEmpty() ? path : QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
}

AppSettings::RememberedApplication TargetSelectionPage::currentProgram() const
{
    AppSettings::RememberedApplication program;
    program.executablePath = currentProgramPath();
    if (program.executablePath.isEmpty()) {
        return program;
    }

    if (tabWidget->currentIndex() == DetectedTab) {
        const ApplicationData &application = currentApplication()->data;
        program.name = QString::fromStdString(application.displayText);
        program.iconPath = applicationIconPath(application);
        program.parameters = QString::fromStdString(application.target.parameters);
        program.extendedRedir = (application.target.flags & MPQD_EXTENDED_REDIR) != 0;
        program.noSpawning = (application.target.flags & MPQD_NO_SPAWNING) != 0;
        program.shuntCount = application.target.shuntCount;
    } else {
        program.name = QFileInfo(program.executablePath).fileName();
        program.parameters = customOptions->parameters();
        program.extendedRedir = customOptions->extendedRedir();
        program.noSpawning = customOptions->noSpawning();
        program.shuntCount = customOptions->shuntCount();
    }
    return program;
}

bool TargetSelectionPage::currentTarget(PatchTarget &target, QString &problem) const
{
    return targetOf(currentProgram(), target, problem);
}

bool TargetSelectionPage::targetOf(const AppSettings::RememberedApplication &application, PatchTarget &target, QString &problem)
{
    problem.clear();
    if (application.executablePath.isEmpty()) {
        return false;
    }

    std::string program;
    if (!toAnsiPath(application.executablePath, program)) {
        problem = unsupportedTextMessage(application.executablePath);
        return false;
    }
    // Diablo II and Warcraft III are started through a launcher, and the game itself is what's patched
    target = patchTargetForPath(program);
    if (!toAnsiText(application.parameters, target.parameters)) {
        problem = unsupportedTextMessage(application.parameters);
        return false;
    }
    target.flags |= (application.extendedRedir ? MPQD_EXTENDED_REDIR : 0) | (application.noSpawning ? MPQD_NO_SPAWNING : 0);
    target.shuntCount = application.shuntCount;
    return true;
}

void TargetSelectionPage::initializePage()
{
    loadSettings();
    QWizardPage::initializePage();
}

void TargetSelectionPage::cleanupPage()
{
    QWizardPage::cleanupPage();
}

void TargetSelectionPage::saveSettings()
{
    AppSettings::PatchTargetPage page;
    page.currentTab = tabWidget->currentIndex();
    page.customTargetPath = customTargetPathEdit->text();
    page.customParameters = customOptions->parameters();
    page.customExtendedRedir = customOptions->extendedRedir();
    page.customShuntCount = customOptions->shuntCount();
    page.customNoSpawning = customOptions->noSpawning();
    // The selected game, if any; without one, the one before is kept
    if (QListWidgetItem *currentItem = gameList->currentItem()) {
        page.selectedGame = currentItem->text();
    }
    AppSettings::setPatchTargetPage(page);
}

void TargetSelectionPage::loadSettings()
{
    const AppSettings::PatchTargetPage page = AppSettings::patchTargetPage();

    {
        const QSignalBlocker blockTabs(tabWidget), blockPath(customTargetPathEdit), blockOptions(customOptions), blockGames(gameList);

        tabWidget->setCurrentIndex(page.currentTab);

        customTargetPathEdit->setText(page.customTargetPath);
        customOptions->setParameters(page.customParameters);
        customOptions->setExtendedRedir(page.customExtendedRedir);
        customOptions->setShuntCount(page.customShuntCount);
        customOptions->setNoSpawning(page.customNoSpawning);

        const QString selectedGame = page.selectedGame;
        if (!selectedGame.isEmpty()) {
            for (int i = 0; i < gameList->count(); ++i) {
                if (gameList->item(i)->text() == selectedGame) {
                    gameList->setCurrentRow(i);
                    break;
                }
            }
        }
    }

    // The signals that would have done this were blocked
    updateGamePath();
    validateTargetPath();
    emit completeChanged();
}

void TargetSelectionPage::validateTargetPath()
{
    QString targetPath = customTargetPathEdit->text().trimmed();

    markField(customTargetPathEdit, targetPath.isEmpty() ? QString() : fileProblem(targetPath));
}

void TargetSelectionPage::onTargetPathChanged()
{
    validateTargetPath();
}

void TargetSelectionPage::populateInstalledGames()
{
    gameList->clear();
    applications.clear();

    // The applications the user saved, which change or add to the supported games
    std::vector<ApplicationData> overrides;
    for (const AppSettings::RememberedApplication &remembered : AppSettings::rememberedApplications()) {
        ApplicationData app;
        app.displayText = remembered.name.toStdString();
        app.target.programPath = remembered.executablePath.toStdString();
        app.iconPath = remembered.iconPath.toStdString();
        app.target.parameters = remembered.parameters.toStdString();
        app.target.flags = (remembered.extendedRedir ? MPQD_EXTENDED_REDIR : 0) | (remembered.noSpawning ? MPQD_NO_SPAWNING : 0);
        app.target.shuntCount = remembered.shuntCount;
        overrides.push_back(app);
    }

    applications = buildInstalledApplicationList(overrides);

    for (const ApplicationEntry& entry : applications) {
        const ApplicationData& app = entry.data;

        QFileInfo fileInfo(QString::fromStdString(app.target.programPath));
        bool pathInvalid = !fileInfo.exists() || !fileInfo.isFile();

        QListWidgetItem *item = new QListWidgetItem(gameList);
        item->setText(QString::fromStdString(app.displayText));

        // A supported game's, or the one the user gave an application of their
        // own, or else its program's, or else, as for one whose file can't be
        // shown, a blank one, so the names stay in line
        QIcon icon(applicationIconPath(app));
        if (icon.pixmap(gameList->iconSize()).isNull()) {
            icon = programIcon(QString::fromStdString(app.target.programPath));
        }
        if (icon.pixmap(gameList->iconSize()).isNull()) {
            QPixmap blank(gameList->iconSize());
            blank.fill(Qt::transparent);
            icon = QIcon(blank);
        }
        item->setIcon(icon);

        if (pathInvalid) {
            QFont font = item->font();
            font.setItalic(true);
            item->setFont(font);
            item->setForeground(Qt::red);
            if (entry.isOverridden && entry.isSupportedGame) {
                item->setToolTip(tr("Executable not found - Right click to reset"));
            } else if (entry.isOverridden) {
                item->setToolTip(tr("Executable not found - Right click to remove"));
            } else {
                item->setToolTip(tr("Executable not found"));
            }
        } else if (entry.isOverridden) {
            QFont font = item->font();
            font.setItalic(true);
            item->setFont(font);
            item->setForeground(Qt::blue);
            if (entry.isSupportedGame) {
                item->setToolTip(tr("Default values modified - Right click to reset"));
            } else {
                item->setToolTip(tr("Custom application - Right click to remove"));
            }
        }
    }

    if (gameList->count() == 0) {
        QListWidgetItem *item = new QListWidgetItem(gameList);
        item->setText(tr("No supported games detected"));
        item->setIcon(QIcon(":/icons/not-found.svg"));
        item->setFlags(Qt::NoItemFlags);
        item->setForeground(Qt::gray);
    }
    updateGamePath();
}

void TargetSelectionPage::updateGamePath()
{
    const ApplicationEntry *application = currentApplication();
    if (!application) {
        gamePathLabel->setPath(QString());
        return;
    }

    // The game that's patched, as for a launcher it's the game beside it, or
    // the path as it is if it can't be used
    AppSettings::RememberedApplication program;
    program.executablePath = QString::fromStdString(application->data.target.programPath);
    PatchTarget target;
    QString problem;
    gamePathLabel->setPath(targetOf(program, target, problem)
        ? fromAnsi(targetProgramPath(target)) : QDir::toNativeSeparators(program.executablePath));
}

void TargetSelectionPage::onGameSelectionChanged(QListWidgetItem *current, QListWidgetItem *previous)
{
    Q_UNUSED(previous);

    updateGamePath();
    if (!current) {
        return;
    }

    emit completeChanged();
}

void TargetSelectionPage::onGameListContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = gameList->itemAt(pos);
    if (!item) {
        return;
    }

    const int row = gameList->row(item);
    if (row < 0 || row >= (int)applications.size() || !applications[row].isOverridden) {
        return;
    }

    const QString appName = item->text();
    const bool isSupportedGame = applications[row].isSupportedGame;

    QMenu contextMenu(this);
    QAction *action;

    if (isSupportedGame) {
        action = contextMenu.addAction(tr("Reset to default values"));
    } else {
        action = contextMenu.addAction(tr("Remove from list"));
    }

    QAction *selectedAction = contextMenu.exec(gameList->mapToGlobal(pos));
    if (selectedAction == action) {
        forgetApplication(appName);
    }
}

void TargetSelectionPage::forgetApplication(const QString &appName)
{
    const QString selected = gameList->currentItem() ? gameList->currentItem()->text() : QString();
    AppSettings::forgetApplication(appName);
    populateInstalledGames();

    // The same game again, if it's still listed, as a supported game is after a reset
    const QList<QListWidgetItem *> same = gameList->findItems(selected, Qt::MatchExactly);
    if (!selected.isEmpty() && !same.isEmpty()) {
        gameList->setCurrentItem(same.first());
    }
    emit completeChanged();
}

void TargetSelectionPage::onBrowseClicked()
{
    QString startDir = AppSettings::lastFolder(AppSettings::Folder::PatchCustomTarget);

    QString fileName = QFileDialog::getOpenFileName(
        this,
        tr("Select Target Executable"),
        startDir,
        tr("Executables (*.exe);;All Files (*.*)")
    );

    if (!fileName.isEmpty()) {
        customTargetPathEdit->setText(fileName);
        AppSettings::setLastFolderOf(AppSettings::Folder::PatchCustomTarget, fileName);

        if (advancedWidget->isVisible()) {
            customOptions->setFocus();
        } else {
            customTargetPathEdit->setFocus();
        }
    }
}


void PatchWizard::addDroppedFiles(const DroppedFiles &files)
{
    mpqPage->setFilesToAdd(files.mpqs);
    mpqPage->setFoldersToAdd(files.folders);
    pluginPage->setFilesToAdd(files.plugins);
}

PatchWizard::PatchWizard(QWidget *parent)
    : QWizard(parent)
    , runningGame(nullptr)
{
    setWindowTitle(tr("MPQDraft Patch Wizard"));
    setWizardStyle(QWizard::ModernStyle);
    setOption(QWizard::HaveHelpButton, false);

    // A window's, rather than a dialog's, with buttons to minimize and maximize it
    setWindowFlags(Qt::Window | Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);

    // Again, as setWindowFlags resets it
    setWindowIcon(QIcon(":/icons/mpqdraft.ico"));

    // The sidebar image, framed. Little room above and below it keeps the wizard low.
    setPixmap(QWizard::WatermarkPixmap, framedSidebarPixmap(QPixmap(":/images/wizard.png"), 10));

    introPage  = new PatchIntroPage(this);
    targetPage = new TargetSelectionPage(this);
    mpqPage    = new MPQSelectionPage(this);
    pluginPage = new PluginPage(PluginPage::Mode::Patch, this);

    addPage(introPage);
    addPage(targetPage);
    addPage(mpqPage);
    addPage(pluginPage);

    // The plugins are told what they'll be used with when the user presses Launch
    pluginPage->setReadinessInput([this]() {
        PatchTarget target;
        QString problem;
        targetPage->currentTarget(target, problem);
        return readinessInput(target, mpqPage->getSelectedMPQs());
    });

    // On the left, away from the buttons that go through the pages
    setOption(QWizard::HaveCustomButton1);
    setButtonText(QWizard::CustomButton1, tr("Add to &Quick Launch..."));
    // Where the program is chosen, the same for the program alone
    setOption(QWizard::HaveCustomButton2);
    setButtonText(QWizard::CustomButton2, tr("&Remember Application..."));
    // Both save what's chosen for later
    const QIcon saveIcon(":/icons/save-to-list.svg");
    button(QWizard::CustomButton1)->setIcon(saveIcon);
    button(QWizard::CustomButton2)->setIcon(saveIcon);
    setButtonLayout({QWizard::CustomButton1, QWizard::CustomButton2, QWizard::Stretch, QWizard::BackButton,
                     QWizard::NextButton, QWizard::FinishButton, QWizard::CancelButton});
    connect(button(QWizard::CustomButton1), &QAbstractButton::clicked, this, &PatchWizard::addQuickLaunch);
    connect(button(QWizard::CustomButton2), &QAbstractButton::clicked, targetPage, &TargetSelectionPage::rememberApplication);
    // Its page says when the tab or the program changes
    connect(targetPage, &QWizardPage::completeChanged, this, &PatchWizard::updateRememberButton);
    connect(introPage->quickLaunches(), &QuickLaunchWidget::launchRequested, this, &PatchWizard::startQuickLaunch);
    connect(pluginPage, &QWizardPage::completeChanged, this, &PatchWizard::updateQuickLaunchButton);
    connect(this, &QWizard::currentIdChanged, this, [this]() {
        updateQuickLaunchButton();
        updateRememberButton();
        // Files may have come or gone since the first page was last shown
        if (currentPage() == introPage) {
            introPage->quickLaunches()->reload();
        }
    });
    updateQuickLaunchButton();
    updateRememberButton();

    // Wide rather than tall, which suits wide screens and the intro text.
    // The side image sets the lowest height.
    setMinimumSize(600, 475);
    resize(820, 540);
}

struct PatchWizard::RunningGame
{
    explicit RunningGame(const GameLaunch &launch) : launcher(launch) {}

    GameLauncher launcher;          // Owns the patcher DLL's copy and the report file
    QThread *waiter = nullptr;      // Waits for the game to end, so the wizard's thread doesn't have to

    ~RunningGame()
    {
        if (waiter) {
            waiter->wait();
            delete waiter;
        }
    }
};

// What the user is told when the game couldn't be started or patched, from what was reported: the
// patcher's own reasons as they are, which are in English, and then the plugins'. If nothing was
// reported, only that it failed, unless a plugin stopped the game, which has then said why itself.
static QString describePatchProblem(const GameLauncher &launcher)
{
    LaunchProblemTexts texts;
    texts.pluginStopped = texts.pluginReported = PatchWizard::tr("A plugin reported a problem in the game:\n\n%1").arg(QString()).toUtf8().toStdString();
    texts.failed = PatchWizard::tr("MPQDraftPatcher failed").toUtf8().toStdString();
    return QString::fromUtf8(describeLaunchProblem(launcher.outcome(), launcher.reports(), texts).c_str());
}

PatchWizard::~PatchWizard()
{
    // Waits for a game nobody has waited for, as the plugin page's plugins have to outlast it
    delete runningGame;
}

void PatchWizard::accept()
{
    // The last page is checked before the game starts, as it's where the plugins are asked
    // whether they're ready. QWizard::accept would only check it afterwards.
    if (runningGame || !validateCurrentPage() || !startPatch()) {
        return;
    }

    // The game is running. The wizard closes, and its caller waits for the game with waitForGame.
    // The page has been checked, so QWizard's own check, which would ask the plugins again, is skipped.
    QDialog::done(QDialog::Accepted);
}

QString PatchWizard::waitForGame(QString *warnings)
{
    QString problem;
    if (warnings) {
        warnings->clear();
    }
    if (!runningGame) {
        return problem;
    }
    std::unique_ptr<RunningGame> game(runningGame);
    runningGame = nullptr;

    // The thread that waits says when the game has ended. Until then, this one is free to respond.
    QEventLoop loop;
    connect(game->waiter, &QThread::finished, &loop, &QEventLoop::quit);
    if (!game->waiter->isFinished()) {
        loop.exec();
    }
    game->waiter->wait();

    // Why the patch failed, if it did, is among what was reported, and so are the plugins' warnings
    problem = describePatchProblem(game->launcher);
    if (warnings) {
        *warnings = QString::fromUtf8(describePluginWarnings(game->launcher.reports()).c_str());
    }
    if (!problem.isEmpty()) {
        qDebug("Problems in the game: %s", qPrintable(problem));
    }
    return problem;
}

PluginManager::ReadinessInput PatchWizard::readinessInput(const PatchTarget &target, const QStringList &mpqs)
{
    PluginManager::ReadinessInput input;
    // As startPatch will patch it: a launcher's game, beside it
    if (!target.programPath.empty()) {
        input.setTarget(target);
    }
    // Higher up in the list takes priority, and the plugins get the lowest first
    for (int i = mpqs.size() - 1; i >= 0; --i) {
        std::string mpq;
        if (toAnsiPath(mpqs[i], mpq)) {
            input.mpqs.push_back(mpq);
        }
    }
    return input;
}

void PatchWizard::updateQuickLaunchButton()
{
    button(QWizard::CustomButton1)->setVisible(currentPage() == pluginPage);
    button(QWizard::CustomButton1)->setEnabled(pluginPage->isComplete());
}

void PatchWizard::updateRememberButton()
{
    const bool onCustomTab = currentPage() == targetPage && targetPage->currentTabIndex() == TargetSelectionPage::CustomTab;
    button(QWizard::CustomButton2)->setVisible(onCustomTab);
    button(QWizard::CustomButton2)->setEnabled(onCustomTab && targetPage->canRememberApplication());
}

void PatchWizard::addQuickLaunch()
{
    AppSettings::QuickLaunch launch;
    launch.program = targetPage->currentProgram();
    launch.mpqs = mpqPage->getSelectedMPQs();
    launch.plugins = pluginPage->selection().tickedEntries();

    QuickLaunchDialog dialog(launch, this);
    if (dialog.exec() == QDialog::Accepted) {
        launch = dialog.quickLaunch();
        AppSettings::saveQuickLaunch(launch);
        introPage->quickLaunches()->reload(launch.name);
    }
}

void PatchWizard::startQuickLaunch(const AppSettings::QuickLaunch &launch)
{
    if (runningGame) {
        return;
    }

    PatchTarget target;
    QString problem;
    if (!TargetSelectionPage::targetOf(launch.program, target, problem)) {
        if (!problem.isEmpty()) {
            QMessageBox::critical(this, tr("Error"), problem);
        }
        return;
    }

    // The last one's are unloaded first, as both may have the same plugin
    quickLaunchPlugins.reset();
    quickLaunchPlugins.reset(new PluginSelection());
    quickLaunchPlugins->setReadinessInput([target, launch]() { return readinessInput(target, launch.mpqs); });
    if (loadQuickLaunchPlugins(launch.plugins) && confirmPlugins(this, quickLaunchPlugins->prepare(), false)
            && startPatch(target, launch.mpqs, *quickLaunchPlugins)) {
        QDialog::done(QDialog::Accepted);
    }
}

bool PatchWizard::loadQuickLaunchPlugins(const QList<AppSettings::PluginEntry> &entries)
{
    for (const AppSettings::PluginEntry &entry : entries) {
        if (PluginSelection::hasCrashed(entry.path)) {
            showPluginCrashed(this, entry.path);
            return false;
        }
        QString error;
        if (!quickLaunchPlugins->load(entry.path, true, error)) {
            showPluginLoadError(this, entry.path, error);
            return false;
        }
        quickLaunchPlugins->setSettingValues(entry.path, entry.settings);
    }
    return true;
}

bool PatchWizard::startPatch()
{
    PatchTarget target;
    QString problem;
    if (!targetPage->currentTarget(target, problem))
    {
        // The page can't be gone on from without a program
        if (!problem.isEmpty())
            QMessageBox::critical(this, tr("Error"), problem);
        return false;
    }
    return startPatch(target, mpqPage->getSelectedMPQs(), pluginPage->selection());
}

bool PatchWizard::startPatch(const PatchTarget &target, const QStringList &mpqs, PluginSelection &plugins)
{
    qDebug() << "=== Patch Configuration ===";
    qDebug() << "Target:"         << fromAnsi(target.programPath);
    qDebug() << "Parameters:"     << (target.parameters.empty() ? QString("(none)") : fromAnsi(target.parameters));
    qDebug() << "Extended Redir:" << ((target.flags & MPQD_EXTENDED_REDIR) ? "Yes" : "No");
    qDebug() << "No Spawning:"    << ((target.flags & MPQD_NO_SPAWNING) ? "Yes" : "No");
    qDebug() << "Shunt Count:"    << target.shuntCount;
    qDebug() << "MPQs:"           << mpqs;
    for (const std::string& plugin : plugins.tickedPaths()) { qDebug() << "Plugin:" << fromAnsi(plugin); }
    qDebug() << "===========================";

    // The selection keeps the old-style plugins loaded, as they're promised, and the
    // files carrying the plugins' settings, until the game has ended
    std::vector<MPQDRAFTPLUGINMODULE> modules;
    QString modulesError;
    if (!plugins.modules(modules, modulesError))
    {
        QMessageBox::critical(this, tr("Error"), modulesError);
        return false;
    }

    // MPQs higher up in the list take priority, but the patcher gives later
    // entries the higher priority, so pass the list bottom to top.
    std::vector<std::string> mpqPaths;
    for (int i = mpqs.size() - 1; i >= 0; --i)
    {
        std::string mpqPath;
        if (!toAnsiPath(mpqs[i], mpqPath))
        {
            QMessageBox::critical(this, tr("Error"), unsupportedTextMessage(mpqs[i]));
            return false;
        }
        mpqPaths.push_back(mpqPath);
    }

    // A copy of the patcher DLL that's only for this patch, which the launcher frees and deletes:
    // on the way out if the game can't be started, or else once the game has ended
    std::string patcherDLLPath;
    if (!extractEmbeddedPatcherDLL(patcherDLLPath))
    {
        QMessageBox::critical(this, tr("Error"), tr("Failed to extract patcher DLL"));
        qDebug("Failed to extract patcher DLL");
        return false;
    }
    const GameLaunch launch = patchLaunch(target, mpqPaths, modules, patcherDLLPath);

    qDebug("Starting the game with %d MPQs and %d modules", (int)launch.mpqs.size(), (int)launch.modules.size());
    std::unique_ptr<RunningGame> game(new RunningGame(launch));
    if (!game->launcher.start())
    {
        // Why it couldn't be started is among what was reported: by the patcher, or by a plugin that stopped it
        const QString problem = describePatchProblem(game->launcher);
        QMessageBox::critical(this, tr("Error"), problem);
        qDebug("The game could not be started: %s", qPrintable(problem));
        return false;
    }

    // The game is running. Waiting for it to end calls no plugin, and is left to a thread of its
    // own, so that this one, which MPQDraft's windows are on, isn't stuck for as long as the game runs.
    GameLauncher *launcher = &game->launcher;
    game->waiter = QThread::create([launcher]() { launcher->wait(); });
    game->waiter->start();
    runningGame = game.release();
    return true;
}
