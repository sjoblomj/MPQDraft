/*
    PluginPage - Plugin selection and configuration page

    This page is shared by both the Patch Wizard and SEMPQ Wizard.
    It allows users to:
    - Browse for plugins
    - Select which plugins to use
    - Configure individual plugins
*/

#ifndef PLUGINPAGE_H
#define PLUGINPAGE_H

#include <QWizardPage>
#include <QListWidget>
#include <QPushButton>
#include <QLabel>
#include "../../core/PluginManager.h"
#include "../../sempq/SEMPQCreator.h"  // For MPQDRAFTPLUGINMODULE

class PluginPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit PluginPage(QWidget *parent = nullptr);
    ~PluginPage();

    std::vector<std::string> getSelectedPluginPaths() const;

    // Plugins to add, ticked, the next time the page is shown
    void setFilesToAdd(const QStringList &paths);
    // Adds plugins the user picked, ticked. One that's already listed is ticked.
    void addPlugins(const QStringList &paths);
    std::vector<MPQDRAFTPLUGINMODULE> getSelectedPluginModules() const;
    bool isComplete() const override;
    void initializePage() override;
    void cleanupPage() override;

private slots:
    void onBrowseClicked();
    void onRemoveClicked();
    void onConfigureClicked();
    void onItemSelectionChanged();
    void onItemChanged(QListWidgetItem *item);

private:
    bool addPlugin(const QString &path, bool showMessages = true);
    void validatePluginSelection();
    void saveSettings();
    void loadSettings();

    QString lastPluginDirectory;
    QStringList filesToAdd;

    QListWidget *pluginListWidget;
    QPushButton *browseButton;
    QPushButton *removeButton;
    QPushButton *configureButton;
    QLabel *warningText;

    // Plugin business logic manager
    PluginManager *pluginManager;
};

#endif // PLUGINPAGE_H
