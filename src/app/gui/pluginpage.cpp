/*
    PluginPage - Plugin selection and configuration page

    This page is shared by both the Patch Wizard and SEMPQ Wizard.
    It allows users to:
    - Browse for plugins
    - Select which plugins to use
    - Configure individual plugins
*/

#include "pluginpage.h"
#include "pluginsettingsdialog.h"
#include "helpers/ansitext.h"
#include "sempqwizard.h"
#include "../../dll/PatcherLimits.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QDir>
#include <QLabel>
#include <QFileInfo>
#include <QIcon>
#include <QSettings>

PluginPage::PluginPage(QWidget *parent)
    : QWizardPage(parent),
      pluginManager(new PluginManager())
{
    setTitle(tr("Select Plugins"));
    setSubTitle(tr("Choose plugins to load. Plugins can add custom patching functionality."));
    setPixmap(
            QWizard::LogoPixmap,
            QPixmap(":/icons/plugin.svg").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation)
    );

    QVBoxLayout *mainLayout = new QVBoxLayout(this);

    // Warning text at top
    warningText = new QLabel(this);
    warningText->setWordWrap(true);
    warningText->hide();
    mainLayout->addWidget(warningText);

    // Horizontal layout for list and buttons
    QHBoxLayout *contentLayout = new QHBoxLayout();

    // Plugin list with checkboxes
    pluginListWidget = new QListWidget(this);
    pluginListWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);
    connect(pluginListWidget, &QListWidget::itemChanged, this, &PluginPage::onItemChanged);
    connect(pluginListWidget, &QListWidget::itemSelectionChanged, this, &PluginPage::onItemSelectionChanged);
    contentLayout->addWidget(pluginListWidget);

    // Buttons
    QVBoxLayout *buttonLayout = new QVBoxLayout();
    browseButton = new QPushButton(tr("Add &Plugin..."), this);
    removeButton = new QPushButton(tr("&Remove"), this);
    configureButton = new QPushButton(tr("&Configure"), this);
    removeButton->setEnabled(false);
    configureButton->setEnabled(false);

    connect(browseButton, &QPushButton::clicked, this, &PluginPage::onBrowseClicked);
    connect(removeButton, &QPushButton::clicked, this, &PluginPage::onRemoveClicked);
    connect(configureButton, &QPushButton::clicked, this, &PluginPage::onConfigureClicked);

    buttonLayout->addWidget(browseButton);
    buttonLayout->addWidget(removeButton);
    buttonLayout->addWidget(configureButton);
    buttonLayout->addStretch();

    contentLayout->addLayout(buttonLayout);
    mainLayout->addLayout(contentLayout);

    settingsSummary = new QLabel(this);
    settingsSummary->setTextFormat(Qt::PlainText);
    settingsSummary->setWordWrap(true);
    settingsSummary->hide();
    mainLayout->addWidget(settingsSummary);
}

PluginPage::~PluginPage()
{
    // PluginManager handles cleanup automatically
    delete pluginManager;
}

// PluginManager identifies plugins by the ANSI path it loaded them from. A path
// that can't be converted never loads, so its key simply won't be found.
static std::string pluginKey(const QString &path)
{
    std::string key;
    toAnsiPath(path, key);
    return key;
}

std::vector<std::string> PluginPage::getSelectedPluginPaths() const
{
    std::vector<std::string> selectedPaths;
    for (int i = 0; i < pluginListWidget->count(); ++i) {
        QListWidgetItem *item = pluginListWidget->item(i);
        if (item->checkState() == Qt::Checked) {
            selectedPaths.push_back(pluginKey(item->data(Qt::UserRole).toString()));
        }
    }
    return selectedPaths;
}

bool PluginPage::getSelectedPluginModules(std::vector<MPQDRAFTPLUGINMODULE> &modules, QString &error)
{
    modules.clear();
    std::string folder;
    if (!getSettingsFolder(folder)) {
        error = tr("A folder for temporary files couldn't be made.");
        return false;
    }

    for (const std::string &pathStr : getSelectedPluginPaths()) {
        // Get all modules for this plugin (plugin DLL + any auxiliary data files), and those carrying its settings
        std::vector<MPQDRAFTPLUGINMODULE> pluginModules = pluginManager->getPluginModules(pathStr);
        std::string settingsError;
        if (!pluginManager->getSettingModules(pathStr, getSettingValues(pathStr), folder, pluginModules, settingsError)) {
            error = QString::fromStdString(settingsError);
            return false;
        }

        // Append to our result
        modules.insert(modules.end(), pluginModules.begin(), pluginModules.end());
    }

    return true;
}

PluginManager::SettingValues PluginPage::getSettingValues(const std::string &path) const
{
    auto it = settingValues.find(path);
    return it == settingValues.end() ? PluginManager::SettingValues() : it->second;
}

bool PluginPage::getSettingsFolder(std::string &folder)
{
    if (!settingsFolder) {
        settingsFolder.reset(new QTemporaryDir());
    }
    return settingsFolder->isValid() && toAnsiPath(settingsFolder->path(), folder);
}

void PluginPage::updateSettingsSummary()
{
    QListWidgetItem *item = pluginListWidget->selectedItems().count() == 1 ? pluginListWidget->currentItem() : nullptr;
    const std::string key = item ? pluginKey(item->data(Qt::UserRole).toString()) : std::string();
    const PluginInfo *info = item ? pluginManager->getPluginInfo(key) : nullptr;
    if (!info || info->description.settings.empty()) {
        settingsSummary->hide();
        return;
    }

    const PluginManager::SettingValues values = getSettingValues(key);
    QStringList parts;
    for (const PluginSetting &setting : info->description.settings) {
        auto given = values.find(setting.name);
        const std::string value = given == values.end() ? setting.defaultValue : given->second;
        parts << tr("%1: %2").arg(QString::fromStdString(setting.label), PluginSettingsDialog::displayValue(setting, value));
    }
    settingsSummary->setText(tr("Settings: %1").arg(parts.join("; ")));
    settingsSummary->show();
}

// QWizardPage override. Returns true if the page is complete and the user can proceed.
// Validates that the selected plugins don't exceed MPQDraft limits.
// For SEMPQ wizard: also validates that at least one plugin is selected if no MPQ was specified.
bool PluginPage::isComplete() const
{
    PluginManager::ValidationResult result = pluginManager->validateSelection(getSelectedPluginPaths());
    if (!result.valid) {
        return false;
    }

    // For SEMPQ wizard: check if we need at least one plugin (when no MPQ is specified)
    QString windowTitle = wizard()->windowTitle();
    if (windowTitle.contains("SEMPQ")) {
        // Find the settings page to check if an MPQ was specified
        for (int pageId : wizard()->pageIds()) {
            QWizardPage *page = wizard()->page(pageId);
            SEMPQSettingsPage *settingsPage = qobject_cast<SEMPQSettingsPage*>(page);
            if (settingsPage) {
                QString mpqPath = settingsPage->getMPQPath().trimmed();
                if (mpqPath.isEmpty()) {
                    // No MPQ specified - require at least one plugin
                    if (getSelectedPluginPaths().empty()) {
                        return false;
                    }
                }
                break;
            }
        }
    }

    return true;
}

void PluginPage::initializePage()
{
    // Load settings first
    loadSettings();

    // Set the button text based on which wizard is using this page
    QString windowTitle = wizard()->windowTitle();

    if (windowTitle.contains("SEMPQ")) {
        // SEMPQ Wizard - this is NOT the last page (the progress page follows),
        // so change Next button to "Create SEMPQ"
        wizard()->setButtonText(QWizard::NextButton, tr("Create &SEMPQ"));
    } else if (windowTitle.contains("Patch")) {
        // Patch Wizard - this IS the last page, so change Finish button to "Launch"
        wizard()->setButtonText(QWizard::FinishButton, tr("&Launch"));
    }

    // Validate plugin selection to show any warnings (e.g., no MPQ and no plugins)
    validatePluginSelection();

    QWizardPage::initializePage();
}

void PluginPage::cleanupPage()
{
    // Reset button text to default when leaving the page
    QString windowTitle = wizard()->windowTitle();

    if (windowTitle.contains("SEMPQ")) {
        // Reset Next button to default "Next >"
        wizard()->setButtonText(QWizard::NextButton, tr("&Next >"));
    } else if (windowTitle.contains("Patch")) {
        // Reset Finish button to default "Finish"
        wizard()->setButtonText(QWizard::FinishButton, tr("&Finish"));
    }

    QWizardPage::cleanupPage();
}

void PluginPage::saveSettings()
{
    QSettings settings;
    QString wizardName = wizard()->windowTitle().contains("SEMPQ") ? "SEMPQWizard" : "PatchWizard";
    settings.beginGroup(wizardName + "/Plugin");

    // Save last plugin directory
    settings.setValue("lastDirectory", lastPluginDirectory);

    // Clear old plugin entries first
    settings.remove("plugins");

    // Save plugin list with checked state (manual index management)
    settings.beginGroup("plugins");
    for (int i = 0; i < pluginListWidget->count(); ++i) {
        settings.beginGroup(QString::number(i));
        QListWidgetItem *item = pluginListWidget->item(i);
        QString pluginPath = item->data(Qt::UserRole).toString();
        settings.setValue("path", pluginPath);
        settings.setValue("checked", item->checkState() == Qt::Checked);
        const PluginManager::SettingValues values = getSettingValues(pluginKey(pluginPath));
        settings.beginGroup("settings");
        for (const auto &value : values) {
            settings.setValue(QString::fromStdString(value.first), QString::fromStdString(value.second));
        }
        settings.endGroup();
        settings.endGroup();
    }
    settings.endGroup();

    settings.endGroup();
}

void PluginPage::loadSettings()
{
    QSettings settings;
    QString wizardName = wizard()->windowTitle().contains("SEMPQ") ? "SEMPQWizard" : "PatchWizard";
    settings.beginGroup(wizardName + "/Plugin");

    // Block signals while loading to avoid triggering saves
    pluginListWidget->blockSignals(true);

    // Restore last plugin directory
    lastPluginDirectory = settings.value("lastDirectory", QDir::currentPath()).toString();

    // Restore plugin list (manual index management)
    settings.beginGroup("plugins");
    int i = 0;
    while (true) {
        settings.beginGroup(QString::number(i));
        if (!settings.contains("path")) {
            settings.endGroup();
            break;
        }

        QString path = settings.value("path").toString();
        bool checked = settings.value("checked", true).toBool();
        PluginManager::SettingValues values;
        settings.beginGroup("settings");
        for (const QString &name : settings.childKeys()) {
            values[name.toStdString()] = settings.value(name).toString().toStdString();
        }
        settings.endGroup();
        settings.endGroup();
        if (!values.empty()) {
            settingValues[pluginKey(path)] = values;
        }

        // Only add if file still exists
        if (QFileInfo::exists(path)) {
            bool added = addPlugin(path, false);  // Don't show messages during load
            if (added) {
                // Find the item we just added and set its check state
                for (int j = 0; j < pluginListWidget->count(); ++j) {
                    QListWidgetItem *item = pluginListWidget->item(j);
                    if (item->data(Qt::UserRole).toString() == path) {
                        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
                        break;
                    }
                }
            }
        }

        ++i;
    }
    settings.endGroup();

    // Unblock signals
    pluginListWidget->blockSignals(false);

    settings.endGroup();
}

bool PluginPage::validatePage()
{
    const std::vector<std::string> selected = getSelectedPluginPaths();
    if (selected.empty()) {
        return true;
    }

    PluginManager::ReadinessInput input = readinessInput ? readinessInput() : PluginManager::ReadinessInput();
    input.plugins = selected;
    input.settings = settingValues;
    std::vector<PluginManager::ReadinessMessage> messages;
    const bool ready = pluginManager->checkReadiness(input, messages);
    if (messages.empty()) {
        return true;
    }

    // Every message, errors first, each with its plugin's name. Plugins' text is
    // shown as it is, not as HTML.
    QString list;
    for (bool errors : {true, false}) {
        for (const PluginManager::ReadinessMessage &message : messages) {
            if (message.error != errors) {
                continue;
            }
            list += QString("<li><b>%1</b> (%2): %3</li>")
                .arg(QString::fromStdString(message.pluginName).toHtmlEscaped(),
                     message.error ? tr("error") : tr("warning"),
                     QString::fromStdString(message.text).toHtmlEscaped());
        }
    }
    list = "<ul>" + list + "</ul>";

    if (!ready) {
        QMessageBox::critical(this, tr("Plugins Not Ready"),
                              tr("These plugins can't be used as things are:") + list
                              + tr("Change what's selected, configure the plugins, or untick them."));
        return false;
    }

    return QMessageBox::warning(this, tr("Plugin Warnings"),
                                tr("These plugins warn about possible problems:") + list
                                + tr("Do you want to continue?"),
                                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

void PluginPage::validatePluginSelection()
{
    PluginManager::ValidationResult result = pluginManager->validateSelection(getSelectedPluginPaths());

    // Update UI based on validation result
    if (!result.valid) {
        QString errorMsg = QString("<font color='#d32f2f'><b>Warning:</b> %1</font>")
                              .arg(QString::fromStdString(result.errorMessage));
        warningText->setText(errorMsg);
        warningText->show();
        return;
    }

    // For SEMPQ wizard: check if we need at least one plugin (when no MPQ is specified)
    QString windowTitle = wizard()->windowTitle();
    if (windowTitle.contains("SEMPQ")) {
        // Find the settings page to check if an MPQ was specified
        for (int pageId : wizard()->pageIds()) {
            QWizardPage *page = wizard()->page(pageId);
            SEMPQSettingsPage *settingsPage = qobject_cast<SEMPQSettingsPage*>(page);
            if (settingsPage) {
                QString mpqPath = settingsPage->getMPQPath().trimmed();
                if (mpqPath.isEmpty() && getSelectedPluginPaths().empty()) {
                    QString errorMsg = QString("<font color='#d32f2f'><b>Warning:</b> %1</font>")
                                          .arg(tr("No MPQ specified. At least one MPQ or one plugin must be selected."));
                    warningText->setText(errorMsg);
                    warningText->show();
                    return;
                }
                break;
            }
        }
    }

    warningText->hide();
}

void PluginPage::onItemChanged(QListWidgetItem *item)
{
    Q_UNUSED(item);
    validatePluginSelection();
    emit completeChanged();
    saveSettings();  // Save whenever items change (check state, etc.)
}

bool PluginPage::addPlugin(const QString &path, bool showMessages)
{
    // Check if already in list widget (avoid duplicates in UI)
    for (int i = 0; i < pluginListWidget->count(); ++i) {
        QListWidgetItem *item = pluginListWidget->item(i);
        if (item->data(Qt::UserRole).toString() == path) {
            return true;  // Already in list
        }
    }

    // Delegate plugin loading to PluginManager
    std::string stdPath;
    QString errorText;
    bool success = toAnsiPath(path, stdPath);
    if (success) {
        std::string errorMessage;
        success = pluginManager->addPlugin(stdPath, errorMessage);
        errorText = fromAnsi(errorMessage);
    } else {
        errorText = unsupportedTextMessage(path);
    }

    if (!success) {
        // Plugin failed to load - add to list in red, but make it non-checkable
        QString displayName = QFileInfo(path).fileName() + tr(" (failed to load)");
        QListWidgetItem *item = new QListWidgetItem(displayName, pluginListWidget);
        // Remove the checkable flag so the checkbox cannot be enabled
        item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
        item->setData(Qt::UserRole, path);
        item->setForeground(Qt::red);
        item->setIcon(QIcon(":/icons/plugin.svg"));

        if (showMessages) {
            QMessageBox::warning(this, tr("Failed to Load Plugin"),
                               tr("Failed to load plugin from:\n%1\n\n%2")
                               .arg(path)
                               .arg(errorText));
        }
        return false;
    }

    // Plugin loaded successfully - get info and add to list
    const PluginInfo *info = pluginManager->getPluginInfo(stdPath);
    if (!info) {
        return false;  // Shouldn't happen
    }

    QString displayName = QString::fromStdString(info->strPluginName);  // Always UTF-8
    if (displayName.isEmpty()) {
        displayName = QFileInfo(path).fileName();
    }

#ifndef _WIN32
    // On non-Windows, show an informational message on the first manual add
    if (showMessages) {
        QMessageBox::information(this, tr("Plugin Loading Not Available"),
                                tr("Plugin loading is only available on Windows.\n\n"
                                       "The plugin will be added to the list, but cannot be "
                                       "configured or validated.\n\n"
                                       "File: %1")
                                .arg(QFileInfo(path).fileName()));
    }
    // Mark dummy entries as not loaded
    if (!info->pPlugin) {
        displayName += tr(" (not loaded)");
    }
#endif

    QListWidgetItem *item = new QListWidgetItem(displayName, pluginListWidget);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(showMessages ? Qt::Checked : Qt::Unchecked);
    item->setData(Qt::UserRole, path);
    item->setIcon(QIcon(":/icons/plugin.svg"));

    if (showMessages) {
        pluginListWidget->setCurrentItem(item);
    }

    return true;
}

void PluginPage::onBrowseClicked()
{
    // Use last directory if available
    QString startDir = lastPluginDirectory.isEmpty() ? QDir::currentPath() : lastPluginDirectory;

    QStringList fileNames = QFileDialog::getOpenFileNames(
        this,
        tr("Select Plugin Files"),
        startDir,
        tr("MPQDraft Plugins (*.qdp *.dll);;All Files (*.*)")
    );

    // Save the directory for next time
    if (!fileNames.isEmpty()) {
        lastPluginDirectory = QFileInfo(fileNames.first()).absolutePath();
    }

    for (const QString &fileName : fileNames) {
        addPlugin(fileName, true);  // Show messages and auto-check when user adds plugin
    }

    saveSettings();  // Save after adding plugins
}

void PluginPage::onRemoveClicked()
{
    QList<QListWidgetItem*> selectedItems = pluginListWidget->selectedItems();

    for (QListWidgetItem *item : selectedItems) {
        QString pluginPath = item->data(Qt::UserRole).toString();

        // Delegate removal to PluginManager
        pluginManager->removePlugin(pluginKey(pluginPath));

        // Remove from list widget
        delete item;
    }

    validatePluginSelection();
    saveSettings();  // Save after removing plugins
}

void PluginPage::onConfigureClicked()
{
    QListWidgetItem *currentItem = pluginListWidget->currentItem();
    if (!currentItem) {
        return;
    }

    QString pluginPath = currentItem->data(Qt::UserRole).toString();
    const std::string key = pluginKey(pluginPath);

    // New-style plugins describe their settings, and MPQDraft shows them
    const PluginInfo *info = pluginManager->getPluginInfo(key);
    if (info && !info->description.id.empty()) {
        if (info->description.settings.empty()) {
            QMessageBox::information(this, tr("No Settings"), tr("This plugin has no settings."));
            return;
        }
        PluginManager *manager = pluginManager;
        PluginSettingsDialog dialog(QString::fromStdString(info->strPluginName), info->description.settings, getSettingValues(key),
            [manager, key](const PluginManager::SettingValues &values) {
                std::vector<std::pair<std::string, std::string>> resolved;
                std::vector<PluginManager::ReadinessMessage> messages;
                QStringList problems;
                if (!manager->resolveSettings(key, values, resolved, messages)) {
                    for (const PluginManager::ReadinessMessage &message : messages) {
                        problems << QString::fromStdString(message.text);
                    }
                }
                return problems.join("\n");
            }, this);
        if (dialog.exec() == QDialog::Accepted) {
            settingValues[key] = dialog.values();
            saveSettings();
            updateSettingsSummary();
        }
        return;
    }

#ifdef _WIN32
    // Get the native window handle for the plugin to use
    // This is how we bridge Qt and the Windows plugin API
    void *hwnd = (void*)winId();

    // Delegate to PluginManager
    if (!pluginManager->configurePlugin(pluginKey(pluginPath), hwnd)) {
        QMessageBox::warning(this, tr("Configuration Failed"),
                           tr("Failed to configure the plugin."));
    }
#else
    QMessageBox::information(this, tr("Not Available"),
                            tr("Plugin configuration is only available on Windows."));
#endif
}

void PluginPage::onItemSelectionChanged()
{
    int selectedCount = pluginListWidget->selectedItems().count();

    // Remove button: enabled if 1 or more items selected
    removeButton->setEnabled(selectedCount >= 1);

    // Configure button: enabled only if exactly 1 item selected AND it's not a failed plugin
    bool enableConfigure = false;
    if (selectedCount == 1) {
        QListWidgetItem *item = pluginListWidget->currentItem();
        QString pluginPath = item->data(Qt::UserRole).toString();
        // Only enable if the plugin loaded successfully
        enableConfigure = pluginManager->isPluginLoaded(pluginKey(pluginPath));
    }
    configureButton->setEnabled(enableConfigure);
    updateSettingsSummary();
}
