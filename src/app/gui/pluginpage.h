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
#include "app/gui/helpers/appsettings.h"
#include "app/gui/helpers/pluginselection.h"
#include <functional>

class PluginPage : public QWizardPage
{
    Q_OBJECT

public:
    // Which wizard the page is in
    enum class Mode { Patch, SEMPQ };

    PluginPage(Mode mode, QWidget *parent = nullptr);

    // The plugins the page shows
    PluginSelection &selection() { return plugins; }

    // Plugins to add, ticked, the next time the page is shown
    void setFilesToAdd(const QStringList &paths);
    // Adds plugins the user picked, ticked. One that's already listed is ticked.
    void addPlugins(const QStringList &paths);

    bool isComplete() const override;
    // Prepares the ticked plugins when the user goes on from this page. Errors
    // keep the user on the page, and warnings ask whether to go on.
    bool validatePage() override;
    void initializePage() override;

    // Set by the wizard: what the plugins will be used with, for their check
    void setReadinessInput(std::function<PluginManager::ReadinessInput()> provider) { plugins.setReadinessInput(provider); }
    // Set by the wizard: whether at least one plugin must be ticked, such as for
    // a SEMPQ without an MPQ
    void setPluginRequired(std::function<bool()> required) { pluginRequired = required; }

private slots:
    void onBrowseClicked();
    void onRemoveClicked();
    void onConfigureClicked();
    void onItemSelectionChanged();
    void onItemChanged(QListWidgetItem *item);

private:
    // Draws the rows into the list, adding items for new ones
    void drawList();
    // The path of the plugin an item shows
    QString pathOf(QListWidgetItem *item) const;
    // Shows what's wrong with the ticked plugins, if anything, above the list
    void updateWarning();
    void showWarning(const QString &text);
    void updateSettingsSummary();
    void saveSettings();
    void loadSettings();
    // Whether a plugin has to be ticked, and none is
    bool isPluginMissing() const;
    // Which wizard's settings the page's are, as each has its own
    AppSettings::Wizard settingsWizard() const;

    const Mode mode;
    // Which pluginListWidget shows, row for row
    PluginSelection plugins;
    QString lastPluginDirectory;
    QStringList filesToAdd;
    std::function<bool()> pluginRequired;

    QListWidget *pluginListWidget;
    QPushButton *browseButton;
    QPushButton *removeButton;
    QPushButton *configureButton;
    QLabel *warningText;
    QLabel *settingsSummary;  // The selected plugin's settings, so none is used unnoticed
};

#endif // PLUGINPAGE_H
