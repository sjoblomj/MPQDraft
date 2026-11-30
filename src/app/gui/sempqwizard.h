/*
    SEMPQWizard - Wizard for creating Self-Executing MPQ files

    This wizard has 5 pages:
    0. Introduction
    1. SEMPQ settings (name, output, MPQ, icon)
    2. Select target executable
    3. Select plugins (PluginPage, in pluginpage.h)
    4. Progress, as the SEMPQ is made
*/

#ifndef SEMPQWIZARD_H
#define SEMPQWIZARD_H

#include <QWizard>
#include <QWizardPage>
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QLabel>
#include <QTabWidget>
#include <QListWidget>
#include <QSpinBox>
#include <QProgressBar>
#include <QTextEdit>
#include <QThread>
#include <atomic>
#include <cstdint>

#include "app/gui/helpers/sempqparamsbuilder.h"
#include "sempq/SEMPQCreator.h"
#include "app/EmbeddedBinaries.h"

// Forward declarations
class PluginPage;
class SEMPQCreationWorker;

//=============================================================================
// Page 0: Introduction
//=============================================================================
class SEMPQIntroPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit SEMPQIntroPage(QWidget *parent = nullptr);
};

//=============================================================================
// Page 1: SEMPQ Settings
//=============================================================================
class SEMPQSettingsPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit SEMPQSettingsPage(QWidget *parent = nullptr);

    QString getSEMPQName() const;
    QString getMPQPath() const;
    QString getIconPath() const;
    QString getOutputPath() const;

    // Override to validate page completion
    bool isComplete() const override;
    bool validatePage() override;
    void initializePage() override;
    void cleanupPage() override;

private slots:
    void onBrowseMPQClicked();
    void onBrowseIconClicked();
    void onBrowseOutputClicked();
    void onMPQPathChanged();
    void onIconPathChanged();
    void onOutputPathChanged();

private:
    void validateMPQPath();
    void validateIconPath();
    void validateOutputPath();
    bool isMPQPathValid() const;
    bool isIconPathValid(QString *errorMessage = nullptr) const;
    bool isOutputPathValid(QString *errorMessage = nullptr) const;
    void updateIconPreview();
    void saveSettings();
    void loadSettings();

    QLineEdit *sempqNameEdit;
    QLineEdit *mpqPathEdit;
    QLineEdit *iconPathEdit;
    QLineEdit *outputPathEdit;
    QPushButton *browseMPQButton;
    QPushButton *browseIconButton;
    QPushButton *browseOutputButton;
    QLabel *mpqIconLabel;
    QLabel *iconPreviewLabel;
    QLabel *outputIconLabel;
};

//=============================================================================
// Page 2: Select Target Program
//=============================================================================
class SEMPQTargetPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit SEMPQTargetPage(QWidget *parent = nullptr);

    // Returns all target settings as a single struct
    SEMPQTargetSettings getTargetSettings() const;

    // Returns the command line parameters
    QString getParameters() const;

    // Override to validate page completion
    bool isComplete() const override;
    void initializePage() override;
    void cleanupPage() override;

private slots:
    void onGameSelectionChanged(QListWidgetItem *current, QListWidgetItem *previous);
    void onBrowseClicked();
    void onCustomPathChanged();
    void onCustomRegistryChanged();
    void onTabChanged(int index);
    void onExtendedRedirChanged(bool checked);
    void onIsFullPathChanged(bool checked);
    void onPasteRegKeyClicked();
    void onPasteRegValueClicked();
    void onPasteExeFileClicked();
    void onPasteTargetFileClicked();

private:
    // The constructor's parts: each tab
    QWidget *createSupportedGamesTab();
    QWidget *createCustomRegistryTab();
    QWidget *createCustomTargetTab();

    void validateCustomPath();
    void updateExtendedRedirCheckbox();
    void updateCustomRegistryPlaceholders();
    void clearWhitespaceOnlyFields();
    const GameComponent* getReferenceComponent() const;
    void saveSettings();
    void loadSettings();

    QTabWidget *tabWidget;

    // Supported Games tab (Mode 1)
    QListWidget *gameList;
    const GameComponent *selectedComponent;

    // Custom Registry tab (Mode 2)
    QLineEdit *customRegKeyEdit;
    QLineEdit *customRegValueEdit;
    QLineEdit *customRegExeEdit;
    QLineEdit *customRegTargetFileEdit;
    QSpinBox *customRegShuntCountSpinBox;
    QCheckBox *customRegIsFullPathCheckbox;
    QCheckBox *customRegNoSpawningCheckbox;
    QLineEdit *customRegParametersEdit;
    QCheckBox *customRegExtendedRedirCheckbox;

    // Paste buttons for Custom Registry
    QPushButton *pasteRegKeyButton;
    QPushButton *pasteRegValueButton;
    QPushButton *pasteExeFileButton;
    QPushButton *pasteTargetFileButton;

    // Labels showing reference game values for checkboxes and spinbox
    QLabel *isFullPathRefLabel;
    QLabel *noSpawningRefLabel;
    QLabel *shuntCountRefLabel;
    QLabel *extendedRedirRefLabel;

    // Custom Target tab (Mode 3)
    QLineEdit *customPathEdit;
    QPushButton *browseButton;
    QLabel *warningLabel;
    QSpinBox *customTargetShuntCountSpinBox;
    QCheckBox *customTargetNoSpawningCheckbox;
    QLineEdit *customTargetParametersEdit;
    QCheckBox *customTargetExtendedRedirCheckbox;

    // Track whether to warn about extended redir changes
    bool warnOnExtendedRedirChange;
};

//=============================================================================
// Page 4: Progress Page
//=============================================================================
class SEMPQProgressPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit SEMPQProgressPage(QWidget *parent = nullptr);
    ~SEMPQProgressPage();

    void initializePage() override;
    bool isComplete() const override;
    void cleanupPage() override;

    void startCreation();

private slots:
    void onProgressUpdate(int progress, const QString& statusText);
    void onCreationComplete(bool success, const QString& message);

private:
    QLabel *statusLabel;
    QProgressBar *progressBar;
    QLabel *percentLabel;
    QTextEdit *progressLog;

    bool creationComplete;

    SEMPQCreationWorker *worker;

    // Progress tracking
    QStringList pluginNames;
    bool hasMPQ;  // Whether an MPQ file was specified
    int lastLoggedProgress = -1;  // The progress the log was last drawn for

    void rebuildProgressLog(int progress);
};

// Worker thread for SEMPQ creation. It's given everything the SEMPQ is made
// from when it's created, on the wizard's thread, and touches neither the
// wizard's pages nor the plugins, which belong to that thread.
class SEMPQCreationWorker : public QThread
{
    Q_OBJECT

public:
    // The text in params is in the system code page, as the SEMPQ creator takes it
    explicit SEMPQCreationWorker(const SEMPQCreationParams &params, QObject *parent = nullptr);

    // Can be called from any thread
    void requestCancellation();

signals:
    void progressUpdate(int progress, const QString& statusText);
    void creationComplete(bool success, const QString& message);

protected:
    void run() override;

private:
    const SEMPQCreationParams params;
    SEMPQCreator creator{embeddedSEMPQBinaries()};
    std::atomic<bool> cancelRequested;
};

//=============================================================================
// Main SEMPQ Wizard
//=============================================================================
class SEMPQWizard : public QWizard
{
    Q_OBJECT

public:
    explicit SEMPQWizard(QWidget *parent = nullptr);

    void accept() override;
    void reject() override;

protected:
    // Leaving the plugin page, for the page that makes the SEMPQ and can't be
    // gone back from, the parameters are checked first (checkSEMPQParams), so
    // that what's wrong can still be put right
    bool validateCurrentPage() override;

public:

    // What the SEMPQ is to be made from, as entered on the pages, with its text
    // in the system code page. Asks the ticked plugins for their files, so it's
    // for the wizard's own thread. Returns false, with the reason, if something
    // entered can't be used.
    bool buildCreationParams(SEMPQCreationParams &params, QString &errorMessage);

private:
    SEMPQIntroPage *introPage;
    SEMPQSettingsPage *settingsPage;
    SEMPQTargetPage *targetPage;
    PluginPage *pluginPage;
    SEMPQProgressPage *progressPage;
};

#endif // SEMPQWIZARD_H
