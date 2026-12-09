/*
    PatchWizard - Wizard for patching a game executable with MPQs and plugins

    This wizard has 4 pages:
    0. Introduction
    1. Select target executable (game to patch)
    2. Select MPQ files to load
    3. Select and configure plugins
*/

#ifndef PATCHWIZARD_H
#define PATCHWIZARD_H

#include <QWizard>
#include "app/gui/helpers/droppedfiles.h"
#include <QWizardPage>
#include <QListWidget>
#include <QTreeWidget>
#include <functional>
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QSpinBox>
#include <QTabWidget>
#include <QGroupBox>

#include "app/gui/mpqpage.h"
#include "app/gui/helpers/patchoptionswidget.h"
#include "app/gui/helpers/rememberapplicationwidget.h"
#include "core/GameDetection.h"
#include "core/PatchTarget.h"
#include <vector>

// Forward declarations
class PluginPage;

//=============================================================================
// Page 0: Introduction
//=============================================================================
class PatchIntroPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit PatchIntroPage(QWidget *parent = nullptr);
};

//=============================================================================
// Page 1: Select Target Executable
//=============================================================================
class TargetSelectionPage : public QWizardPage
{
    Q_OBJECT

public:
    // The tabs, in their order
    enum Tab { DetectedTab, CustomTab };

    explicit TargetSelectionPage(QWidget *parent = nullptr);

    // The program chosen on the current tab, with its options, as the patcher
    // takes it: found by its path, with a launcher's game as the target, and its
    // text in the system code page. Returns false if none is chosen, or with
    // why in problem if its path or parameters can't be in that code page.
    bool currentTarget(PatchTarget &target, QString &problem) const;

    // Forgets a remembered application, as its menu does: a supported game is
    // reset to how MPQDraft has it, and stays selected, and another is removed
    void forgetApplication(const QString &appName);

    // Override to validate page completion
    bool isComplete() const override;
    void initializePage() override;
    void cleanupPage() override;

private slots:
    void onBrowseClicked();
    void onTargetPathChanged();
    void onGameSelectionChanged(QListWidgetItem *current, QListWidgetItem *previous);
    void onGameListContextMenu(const QPoint &pos);

private:
    // The constructor's parts: each tab, and the custom tab's sections
    void addDetectedGamesTab();
    void addCustomExecutableTab();
    void addAdvancedSettings(QWidget *customScrollWidget, QVBoxLayout *customLayout);

    // The selected application on the detected games' tab, if any
    const ApplicationEntry *currentApplication() const;
    // The path of the program chosen on the current tab, full, or empty
    QString currentProgramPath() const;

    void validateTargetPath();
    void populateInstalledGames();
    void saveSettings();
    void loadSettings();

    QTabWidget *tabWidget;

    // Detected Games tab, and the applications it lists, row for row
    QListWidget *gameList;
    std::vector<ApplicationEntry> applications;

    // Custom Executable tab
    QLineEdit *customTargetPathEdit;
    PatchOptionsWidget *customOptions;
    QPushButton *customBrowseButton;
    QWidget *advancedWidget;
    RememberApplicationWidget *rememberApplication;
};

//=============================================================================
// Main Patch Wizard
//=============================================================================
class PatchWizard : public QWizard
{
    Q_OBJECT

public:
    explicit PatchWizard(QWidget *parent = nullptr);
    ~PatchWizard();

    // Adds files dropped on MPQDraft to the MPQ and plugin pages, ticked
    void addDroppedFiles(const DroppedFiles &files);

    // Starts the game. If it can't be started, the user is told why, and the
    // wizard stays open with everything as it was entered. Otherwise the wizard
    // closes with the game running, and waitForGame is to be called.
    void accept() override;

    // If the wizard has started a game, waits until it has ended, with
    // MPQDraft's windows free to respond meanwhile. Returns what the user
    // should be told went wrong in the game, or nothing. Returns at once, with
    // nothing, if no game is running. warnings, if given, gets the warnings
    // the plugins reported in the game, which aren't problems, or nothing.
    QString waitForGame(QString *warnings = nullptr);

private:
    PatchIntroPage *introPage;
    TargetSelectionPage *targetPage;
    MPQSelectionPage *mpqPage;
    PluginPage *pluginPage;

    // The game that was started, until waitForGame has seen it end
    struct RunningGame;
    RunningGame *runningGame;

    // Starts the game, on the wizard's own thread, as the plugins are asked
    // about it first. Returns false, having told the user why, if it couldn't
    // be started.
    bool startPatch();
};

#endif // PATCHWIZARD_H
