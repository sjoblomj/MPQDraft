/*
    SEMPQTargetPage - The SEMPQ wizard's program to patch, and how the SEMPQ finds it
*/

#ifndef SEMPQTARGETPAGE_H
#define SEMPQTARGETPAGE_H

#include <QWizardPage>
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QLabel>
#include <QTabWidget>
#include <QListWidget>

#include "sempq/SEMPQParamsBuilder.h"
#include "app/gui/helpers/patchoptionswidget.h"

//=============================================================================
// Page 2: Select Target Program
//=============================================================================
class SEMPQTargetPage : public QWizardPage
{
    Q_OBJECT

public:
    // The tabs, in their order: one for each way of finding the program
    enum Tab { SupportedGamesTab, CustomRegistryTab, CustomTargetTab };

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
    Tab currentTab() const;

    QTabWidget *tabWidget;

    // Supported Games tab (Mode 1)
    QListWidget *gameList;
    const GameComponent *selectedComponent;

    // Custom Registry tab (Mode 2)
    QLineEdit *customRegKeyEdit;
    QLineEdit *customRegValueEdit;
    QLineEdit *customRegExeEdit;
    QLineEdit *customRegTargetFileEdit;
    QCheckBox *customRegIsFullPathCheckbox;
    PatchOptionsWidget *customRegOptions;

    // Paste buttons for Custom Registry
    QPushButton *pasteRegKeyButton;
    QPushButton *pasteRegValueButton;
    QPushButton *pasteExeFileButton;
    QPushButton *pasteTargetFileButton;

    // The value the reference game has for whether the registry has the full path
    QLabel *isFullPathRefLabel;

    // Custom Target tab (Mode 3)
    QLineEdit *customPathEdit;
    QPushButton *browseButton;
    QLabel *warningLabel;
    PatchOptionsWidget *customTargetOptions;

    // Track whether to warn about extended redir changes
    bool warnOnExtendedRedirChange;
};

#endif // SEMPQTARGETPAGE_H
