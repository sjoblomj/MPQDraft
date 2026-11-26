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
#include "helpers/droppedfiles.h"
#include <QWizardPage>
#include <QListWidget>
#include <QTreeWidget>
#include <functional>
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QLabel>
#include <QSpinBox>
#include <QTabWidget>
#include <QGroupBox>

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
// Page 2: Select MPQ Files
//=============================================================================
// The MPQ list, which lets entries be dragged. The page decides where they go,
// as an MPQ in a folder can only be copied out of it, and a folder can't go in
// another.
class MPQTreeWidget : public QTreeWidget
{
public:
    using QTreeWidget::QTreeWidget;
    std::function<void(QTreeWidgetItem *parent, int row)> dropped;

    void dropEvent(QDropEvent *event) override;
};

// The list holds MPQs and folders. A folder's MPQs are listed under it, not
// those in its subfolders, and are looked up again whenever the page is shown.
// An MPQ in a folder can also be listed outside it, as a copy that's ticked
// together with it. It's then loaded where the copy is.
class MPQSelectionPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit MPQSelectionPage(QWidget *parent = nullptr);

    // The ticked MPQs, each once, in the order they're loaded
    QStringList getSelectedMPQs() const;

    // MPQs to add, ticked, the next time the page is shown
    void setFilesToAdd(const QStringList &paths);
    // Folders to add the next time the page is shown
    void setFoldersToAdd(const QStringList &folders);
    // Adds MPQs the user picked, ticked. One that's already listed is ticked.
    void addMPQs(const QStringList &paths);
    // Adds a folder with its MPQs unticked, unless it's already listed
    void addFolder(const QString &folder);
    bool isComplete() const override;
    bool validatePage() override;
    void initializePage() override;
    void cleanupPage() override;

private slots:
    void onAddClicked();
    void onAddFolderClicked();
    void onRemoveClicked();
    void onMoveUpClicked();
    void onMoveDownClicked();
    void onItemChanged(QTreeWidgetItem *item, int column);
    void onSelectionChanged();

private:
    void validateMPQList();
    QTreeWidgetItem *addMPQFile(const QString &fileName, bool checked);
    QTreeWidgetItem *listedFolder(const QString &folder) const;
    QTreeWidgetItem *listedOutsideFolders(const QString &path) const;
    void setChecked(const QString &path, Qt::CheckState state);
    QTreeWidgetItem *place(QTreeWidgetItem *item, QTreeWidgetItem *parent, int row);
    void onDropped(QTreeWidgetItem *parent, int row);
    void selectOnly(QTreeWidgetItem *item);
    void saveSettings();
    void loadSettings();

    QString lastMPQDirectory;
    QStringList filesToAdd;
    QStringList foldersToAdd;
    bool settingChecks = false;

    MPQTreeWidget *mpqListWidget;
    QPushButton *addButton;
    QPushButton *addFolderButton;
    QPushButton *removeButton;
    QPushButton *moveUpButton;
    QPushButton *moveDownButton;
    QLabel *warningLabel;
};

//=============================================================================
// Main Patch Wizard
//=============================================================================
class PatchWizard : public QWizard
{
    Q_OBJECT

public:
    explicit PatchWizard(QWidget *parent = nullptr);

    // Adds files dropped on MPQDraft to the MPQ and plugin pages, ticked
    void addDroppedFiles(const DroppedFiles &files);

    void accept() override;

private:
    PatchIntroPage *introPage;
    TargetSelectionPage *targetPage;
    MPQSelectionPage *mpqPage;
    PluginPage *pluginPage;

    void performPatch();
};

#endif // PATCHWIZARD_H
