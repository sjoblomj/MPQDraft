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
#include <QWizardPage>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QLabel>
#include <QSpinBox>
#include <QTabWidget>
#include <QGroupBox>

#include "mpqpage.h"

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
    explicit TargetSelectionPage(QWidget *parent = nullptr);

    QString getTargetPath() const;
    QString getParameters() const;
    bool useExtendedRedir() const;
    int getShuntCount() const;
    bool useNoSpawning() const;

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
    void validateTargetPath();
    void populateInstalledGames();
    void saveSettings();
    void loadSettings();

    QTabWidget *tabWidget;

    // Detected Games tab
    QListWidget *gameList;

    // Custom Executable tab
    QLineEdit *customTargetPathEdit;
    QLineEdit *customParametersEdit;
    QCheckBox *customExtendedRedirCheck;
    QSpinBox *customShuntCountSpinBox;
    QCheckBox *customNoSpawningCheck;
    QPushButton *customBrowseButton;
    QWidget *advancedWidget;
};

//=============================================================================
// Main Patch Wizard
//=============================================================================
class PatchWizard : public QWizard
{
    Q_OBJECT

public:
    explicit PatchWizard(QWidget *parent = nullptr);

    void accept() override;

private:
    PatchIntroPage *introPage;
    TargetSelectionPage *targetPage;
    MPQSelectionPage *mpqPage;
    PluginPage *pluginPage;

    void performPatch();
};

#endif // PATCHWIZARD_H
