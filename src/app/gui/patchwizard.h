/*
    patchwizard.h : Patches a game and starts it. The pages are the introduction,
    with the quick launches, the program (both here), the MPQs (mpqpage.h) and the
    plugins (pluginpage.h).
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
#include "app/gui/helpers/appsettings.h"
#include "app/gui/helpers/patchoptionswidget.h"
#include "core/GameDetection.h"
#include "core/PatchTarget.h"
#include "core/PluginManager.h"
#include <memory>
#include <vector>

class PathLabel;
class QComboBox;
struct GameComponent;
class PluginPage;
class PluginSelection;
class QuickLaunchWidget;

class PatchIntroPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit PatchIntroPage(QWidget *parent = nullptr);

    // The saved launches, below the text
    QuickLaunchWidget *quickLaunches() const { return quickLaunchWidget; }

private:
    QuickLaunchWidget *quickLaunchWidget;
};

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
    // The same for a program given as currentProgram does
    static bool targetOf(const AppSettings::RememberedApplication &program, PatchTarget &target, QString &problem);
    // The program chosen on the current tab, with its options, name and icon, as
    // it's kept. Its path is empty if none is chosen.
    AppSettings::RememberedApplication currentProgram() const;

    // Forgets a remembered application, as its menu does: a supported game is
    // reset to how MPQDraft has it, and stays selected, and another is removed
    void forgetApplication(const QString &appName);

    // Whether the custom tab's program can be remembered, with its options,
    // which it can on that tab if it's there
    bool canRememberApplication() const;
    // The tab that's shown
    Tab currentTabIndex() const { return (Tab)tabWidget->currentIndex(); }
    // Asks for a name and an icon, and remembers the custom tab's program, with
    // its options, so it's listed with the detected games
    void rememberApplication();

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
    // The supported games whose options can be filled in on the custom tab
    void addGameDefaults(QWidget *parent, QVBoxLayout *layout);
    // Fills in the options of the game chosen there, if any
    void onGameDefaultsChosen(int index);
    // Leaves the chosen game once the options aren't its own
    void onCustomOptionsChanged();

    // The selected application on the detected games' tab, if any
    const ApplicationEntry *currentApplication() const;
    // The path of the program chosen on the current tab, full, or empty
    QString currentProgramPath() const;

    void validateTargetPath();
    void populateInstalledGames();
    // Shows the selected game's path below the list
    void updateGamePath();
    void saveSettings();
    void loadSettings();

    QTabWidget *tabWidget;

    // Detected Games tab, and the applications it lists, row for row
    QListWidget *gameList;
    std::vector<ApplicationEntry> applications;
    // The path of the selected one's program, as it's patched
    PathLabel *gamePathLabel;

    QLineEdit *customTargetPathEdit;
    PatchOptionsWidget *customOptions;
    // None, and then the supported games' components, row for row
    QComboBox *customDefaultsCombo;
    std::vector<const GameComponent *> defaultsComponents;
    QPushButton *customBrowseButton;
    QWidget *advancedWidget;
};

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
    // The plugins of the quick launch that was last started, which have to outlast its game
    std::unique_ptr<PluginSelection> quickLaunchPlugins;

    // The game that was started, until waitForGame has seen it end
    struct RunningGame;
    RunningGame *runningGame;

    // Starts the game, on the wizard's own thread, as the plugins are asked
    // about it first. The first MPQ has the highest priority. The plugins have
    // been checked by their page. Returns false, having told the user why, if
    // it couldn't be started.
    bool startPatch(const PatchTarget &target, const QStringList &mpqs, PluginSelection &plugins);
    // The same with what's chosen on the pages
    bool startPatch();

    // What the plugins are told they'll be used with
    static PluginManager::ReadinessInput readinessInput(const PatchTarget &target, const QStringList &mpqs);

    // Saves what's chosen on the pages, under a name the user gives
    void addQuickLaunch();
    // Starts a saved launch, as accept does what's chosen on the pages, which are left as they are
    void startQuickLaunch(const AppSettings::QuickLaunch &launch);
    // Loads its plugins. Returns false, having told the user why, if one can't be.
    bool loadQuickLaunchPlugins(const QList<AppSettings::PluginEntry> &entries);
    // The last page has the button that saves a quick launch
    void updateQuickLaunchButton();
    // The program page's custom tab has the one that remembers the application
    void updateRememberButton();
};

#endif // PATCHWIZARD_H
