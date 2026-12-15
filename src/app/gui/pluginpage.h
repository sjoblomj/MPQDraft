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
#include "core/PluginManager.h"
#include "app/gui/helpers/appsettings.h"
#include "app/gui/helpers/pluginlist.h"
#include "sempq/SEMPQCreator.h"  // For MPQDRAFTPLUGINMODULE
#include <QScopedPointer>
#include <QTemporaryDir>
#include <functional>
#include <map>

class PluginPage : public QWizardPage
{
    Q_OBJECT

public:
    // Which wizard the page is in, or that it's for one of the patch wizard's quick
    // launches: never shown, and only there to load the launch's plugins and check
    // them as the page does. It then remembers nothing, and says what's wrong in
    // messages of its own.
    enum class Mode { Patch, SEMPQ, QuickLaunch };

    PluginPage(Mode mode, QWidget *parent = nullptr);
    ~PluginPage();

    std::vector<std::string> getSelectedPluginPaths() const;
    // The ticked plugins, with the settings the user gave them
    QList<AppSettings::PluginEntry> selectedPlugins() const;
    // For a quick launch: loads its plugins, ticked. Returns false, having told the
    // user why, if one can't be loaded.
    bool loadQuickLaunchPlugins(const QList<AppSettings::PluginEntry> &entries);

    // Plugins to add, ticked, the next time the page is shown
    void setFilesToAdd(const QStringList &paths);
    // Adds plugins the user picked, ticked. One that's already listed is ticked.
    void addPlugins(const QStringList &paths);
    // The selected plugins' modules, including those carrying their settings,
    // as validatePage prepared them, or prepared now if anything has changed
    // since. Returns false with why in error if those can't be made.
    bool getSelectedPluginModules(std::vector<MPQDRAFTPLUGINMODULE> &modules, QString &error);
    // The values the user gave a plugin's settings, by its path in the system
    // code page. Settings without one get their defaults.
    PluginManager::SettingValues getSettingValues(const std::string &path) const;
    // A folder for the files that carry plugins' settings into the game, which
    // lasts as long as the page. Returns false if it can't be made.
    bool getSettingsFolder(std::string &folder);
    bool isComplete() const override;

    // Prepares the selected plugins with PluginManager::prepare when the user
    // goes on from this page, which asks them whether they're ready. Errors keep
    // the user on the page, and warnings ask whether to go on.
    bool validatePage() override;

    // Set by the wizard: what the plugins will be used with, for their check
    void setReadinessInput(std::function<PluginManager::ReadinessInput()> provider) { readinessInput = provider; }
    // Set by the wizard: whether at least one plugin must be ticked, such as for
    // a SEMPQ without an MPQ
    void setPluginRequired(std::function<bool()> required) { pluginRequired = required; }
    void initializePage() override;

private slots:
    void onBrowseClicked();
    void onRemoveClicked();
    void onConfigureClicked();
    void onItemSelectionChanged();
    void onItemChanged(QListWidgetItem *item);

private:
    // Adds a plugin the user picked, ticked, loading it unless it's loaded.
    // One that's already listed keeps its place.
    void addPlugin(const QString &path);
    // Loads the plugin and lists it, as loaded or as having failed, in its
    // place if it's listed. Says why it failed if showMessages is set.
    bool loadPlugin(const QString &path, bool wanted, bool showMessages);
    // Draws the rows into the list, adding items for new ones
    void drawList();
    // The path of the plugin an item shows
    QString pathOf(QListWidgetItem *item) const;
    void validatePluginSelection();
    // Prepares the ticked plugins, as validatePage and getSelectedPluginModules do
    bool prepareSelection(PluginManager::Preparation &prepared, QString &error);
    void updateSettingsSummary();
    // Greys out the plugins that can't be used with what the wizard is set to,
    // and gives back the ticks of those that can again. Only plugins that are
    // loaded are asked about the program, unless askPlugins is set, when the
    // ticked ones are loaded to be asked.
    void updateCompatibility(bool askPlugins = false);
    void saveSettings();
    void loadSettings();

    QString lastPluginDirectory;
    QStringList filesToAdd;

    // The plugins listed, which pluginListWidget shows, row for row
    PluginList plugins;
    QListWidget *pluginListWidget;
    QPushButton *browseButton;
    QPushButton *removeButton;
    QPushButton *configureButton;
    QLabel *warningText;
    QLabel *settingsSummary;  // The selected plugin's settings, so none is used unnoticed

    // The values the user gave plugins' settings, by plugin path in the system code page
    std::map<std::string, PluginManager::SettingValues> settingValues;
    QScopedPointer<QTemporaryDir> settingsFolder;

    // What validatePage last prepared, for the plugins and settings it was for
    PluginManager::Preparation prepared;
    std::vector<std::string> preparedSelection;
    std::map<std::string, PluginManager::SettingValues> preparedSettings;
    bool isPrepared = false;

    // Plugin business logic manager
    PluginManager *pluginManager;

    std::function<PluginManager::ReadinessInput()> readinessInput;
    std::function<bool()> pluginRequired;
    Mode mode;

    // Which wizard's settings the page's are, as each has its own
    AppSettings::Wizard settingsWizard() const;
};

#endif // PLUGINPAGE_H
