/*
    PluginPage - Plugin selection and configuration page

    This page is shared by both the Patch Wizard and SEMPQ Wizard.
    It allows users to:
    - Browse for plugins
    - Select which plugins to use
    - Configure individual plugins
*/

#include "app/gui/pluginpage.h"
#include "app/gui/pluginsettingsdialog.h"
#include "app/gui/helpers/ansitext.h"
#include "app/gui/helpers/samepath.h"
#include "app/gui/helpers/coremessagetext.h"
#include "core/PatcherLimits.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QDir>
#include <QLabel>
#include <QFileInfo>
#include <QIcon>
#include <QSettings>

PluginPage::PluginPage(Mode mode, QWidget *parent)
    : QWizardPage(parent),
      pluginManager(new PluginManager()),
      mode(mode)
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
    pluginListWidget->setObjectName("pluginListWidget");
    pluginListWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);
    connect(pluginListWidget, &QListWidget::itemChanged, this, &PluginPage::onItemChanged);
    connect(pluginListWidget, &QListWidget::itemSelectionChanged, this, &PluginPage::onItemSelectionChanged);
    contentLayout->addWidget(pluginListWidget);

    // Buttons
    QVBoxLayout *buttonLayout = new QVBoxLayout();
    browseButton = new QPushButton(tr("Add &Plugin..."), this);
    removeButton = new QPushButton(tr("&Remove"), this);
    configureButton = new QPushButton(tr("&Configure"), this);
    configureButton->setObjectName("configureButton");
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

// What the list's items hold, besides the path in Qt::UserRole
enum {
    // The item's text without why the plugin can't be used, for plugins that loaded
    BaseTextRole = Qt::UserRole + 1,
    // For a plugin that can't be used with what's chosen: whether the user had ticked it
    WantedRole = Qt::UserRole + 2,
    // Set on a plugin that crashed MPQDraft as it was loaded, which isn't loaded again
    CrashedRole = Qt::UserRole + 3
};

/*
    Plugins that crash MPQDraft as they're loaded. An old-style plugin has to be
    loaded, which runs its code, to learn its name, and every plugin on the page's
    list was loaded each time it opened. So one that crashed MPQDraft as it was
    loaded crashed it each time after that, and could only be taken off the list
    in the registry. So the path of each plugin is noted in the settings while
    it's loaded. If it's still there next time, MPQDraft crashed then, and the
    plugin is kept on a list of those that did, which both wizards share. They
    list it without loading it, until the user removes it or adds it again, which
    is taken as wanting to try it again.
*/
static const char *const LOADING_PLUGIN_KEY = "PluginCrashes/loading";
static const char *const CRASHED_PLUGINS_KEY = "PluginCrashes/crashed";

// A warning under the list, in red. The text is shown as it is, not as HTML.
static QString warningHtml(const QString &text)
{
    return QString("<font color='#d32f2f'><b>%1</b> %2</font>").arg(PluginPage::tr("Warning:"), text.toHtmlEscaped());
}

// The plugins that crashed MPQDraft as they were loaded, including one being loaded when it last ended
static QStringList crashedPlugins()
{
    QSettings settings;
    QStringList crashed = settings.value(CRASHED_PLUGINS_KEY).toStringList();
    const QString loading = settings.value(LOADING_PLUGIN_KEY).toString();
    if (!loading.isEmpty()) {
        crashed << loading;
        settings.setValue(CRASHED_PLUGINS_KEY, crashed);
        settings.remove(LOADING_PLUGIN_KEY);
    }
    return crashed;
}

static bool hasCrashed(const QString &path)
{
    for (const QString &crashed : crashedPlugins()) {
        if (isSamePath(crashed, path)) {
            return true;
        }
    }
    return false;
}

static void forgetCrash(const QString &path)
{
    QStringList crashed = crashedPlugins();
    for (int i = crashed.size() - 1; i >= 0; --i) {
        if (isSamePath(crashed[i], path)) {
            crashed.removeAt(i);
        }
    }
    QSettings settings;
    if (crashed.isEmpty()) {
        settings.remove(CRASHED_PLUGINS_KEY);
    } else {
        settings.setValue(CRASHED_PLUGINS_KEY, crashed);
    }
}

// Marks the plugin as being loaded, or with an empty path, that it's done, written out at once, as MPQDraft may not get to write it later
static void noteLoading(const QString &path)
{
    QSettings settings;
    if (path.isEmpty()) {
        settings.remove(LOADING_PLUGIN_KEY);
    } else {
        settings.setValue(LOADING_PLUGIN_KEY, path);
    }
    settings.sync();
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

    // In the order they're loaded in: as listed, except that a plugin comes
    // after those it says it needs or is loaded after. If they can't be used
    // together, validating the selection says why, and they stay as listed.
    // Only plugins the manager has are ordered, so the rest keep their places.
    std::vector<std::string> ordered;
    CoreMessage error;
    if (pluginManager->orderSelection(selectedPaths, ordered, error) && ordered.size() == selectedPaths.size()) {
        return ordered;
    }
    return selectedPaths;
}

bool PluginPage::prepareSelection(PluginManager::Preparation &result, QString &error)
{
    std::string folder;
    if (!getSettingsFolder(folder)) {
        error = tr("A folder for temporary files couldn't be made.");
        return false;
    }

    PluginManager::ReadinessInput input = readinessInput ? readinessInput() : PluginManager::ReadinessInput();
    input.settings = settingValues;
    if (pluginManager->prepare(getSelectedPluginPaths(), input, folder, result)) {
        return true;
    }
    if (!result.error.empty()) {
        error = result.errorPlugin.empty() ? coreMessageText(result.error)
            : tr("Plugin '%1': %2").arg(QString::fromUtf8(result.errorPlugin.c_str()), coreMessageText(result.error));
    }
    return false;
}

bool PluginPage::getSelectedPluginModules(std::vector<MPQDRAFTPLUGINMODULE> &modules, QString &error)
{
    modules.clear();
    if (isPrepared && preparedSelection == getSelectedPluginPaths() && preparedSettings == settingValues) {
        modules = prepared.modules;
        return true;
    }

    PluginManager::Preparation now;
    if (!prepareSelection(now, error)) {
        if (error.isEmpty()) {
            error = tr("The plugins can't be used as things are.");
        }
        return false;
    }
    modules = now.modules;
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
    QListWidgetItem *item = pluginListWidget->selectedItems().count() == 1 ? pluginListWidget->selectedItems().first() : nullptr;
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
    // Without running plugins that haven't been: validatePage does once they're used
    PluginManager::ValidationResult result = pluginManager->validateSelection(getSelectedPluginPaths(), false);
    if (!result.valid) {
        return false;
    }

    return !(pluginRequired && pluginRequired() && getSelectedPluginPaths().empty());
}

QString PluginPage::settingsGroup() const
{
    return (mode == Mode::SEMPQ ? "SEMPQWizard" : "PatchWizard") + QString("/Plugin");
}

void PluginPage::setFilesToAdd(const QStringList &paths)
{
    filesToAdd = paths;
}

void PluginPage::initializePage()
{
    // Load settings first
    loadSettings();

    // Add the dropped plugins, ticked, as the Browse button does
    if (!filesToAdd.isEmpty()) {
        addPlugins(filesToAdd);
        filesToAdd.clear();
    }

    // Set the button text based on which wizard is using this page
    if (mode == Mode::SEMPQ) {
        // SEMPQ Wizard - this is NOT the last page (the progress page follows),
        // so change Next button to "Create SEMPQ"
        wizard()->setButtonText(QWizard::NextButton, tr("Create &SEMPQ"));
    } else {
        // Patch Wizard - this IS the last page, so change Finish button to "Launch"
        wizard()->setButtonText(QWizard::FinishButton, tr("&Launch"));
    }

    // The game may have changed since the page was last shown
    updateCompatibility();

    // Validate plugin selection to show any warnings (e.g., no MPQ and no plugins)
    validatePluginSelection();

    QWizardPage::initializePage();
}

void PluginPage::cleanupPage()
{
    // Reset button text to default when leaving the page
    if (mode == Mode::SEMPQ) {
        // Reset Next button to default "Next >"
        wizard()->setButtonText(QWizard::NextButton, tr("&Next >"));
    } else {
        // Reset Finish button to default "Finish"
        wizard()->setButtonText(QWizard::FinishButton, tr("&Finish"));
    }

    QWizardPage::cleanupPage();
}

void PluginPage::saveSettings()
{
    QSettings settings;
    settings.beginGroup(settingsGroup());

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
        // A plugin that can't be used with the game keeps the tick the user gave it
        const QVariant wanted = item->data(WantedRole);
        settings.setValue("checked", wanted.isValid() ? wanted.toBool() : item->checkState() == Qt::Checked);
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
    settings.beginGroup(settingsGroup());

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

        // A plugin that's missing, crashed MPQDraft, or fails to load, keeps its place and its tick, for when it's back
        if (!QFileInfo::exists(path)) {
            addMissingPlugin(path, checked);
        } else if (hasCrashed(path)) {
            addCrashedPlugin(path, checked);
        } else {
            bool added = addPlugin(path, false);  // Don't show messages during load
            // Find the item we just added and set its check state
            for (int j = 0; j < pluginListWidget->count(); ++j) {
                QListWidgetItem *item = pluginListWidget->item(j);
                if (item->data(Qt::UserRole).toString() == path) {
                    if (added) {
                        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
                    } else {
                        item->setData(WantedRole, checked);
                    }
                    break;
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
    // The ticked plugins are about to be used, so they're run now, and asked whether they can be used with the program
    const std::vector<std::string> ticked = getSelectedPluginPaths();
    updateCompatibility(true);
    const std::vector<std::string> selected = getSelectedPluginPaths();
    if (selected.size() != ticked.size()) {
        QString refused;
        for (const std::string &path : ticked) {
            if (std::find(selected.begin(), selected.end(), path) == selected.end()) {
                const PluginInfo *info = pluginManager->getPluginInfo(path);
                refused += QString("<li>%1</li>").arg((info && !info->strPluginName.empty()
                    ? QString::fromStdString(info->strPluginName) : fromAnsi(path)).toHtmlEscaped());
            }
        }
        validatePluginSelection();
        emit completeChanged();
        QMessageBox::critical(this, tr("Plugins Can't Be Used"),
                              tr("These plugins can't be used with this program, and have been unticked:")
                              + "<ul>" + refused + "</ul>");
        return false;
    }
    if (selected.empty()) {
        return true;
    }

    // Ordered, checked, asked whether they're ready, and their modules made, in one go
    isPrepared = false;
    QString error;
    const bool ready = prepareSelection(prepared, error);
    if (!ready && !prepared.error.empty()) {
        // Such as too many plugins once their own files are counted, which is shown on the page
        validatePluginSelection();
        if (prepared.errorPlugin.empty()) {
            warningText->setText(warningHtml(error));
            warningText->show();
            emit completeChanged();
        } else {
            QMessageBox::critical(this, tr("Error"), error);
        }
        return false;
    }
    if (ready) {
        preparedSelection = selected;
        preparedSettings = settingValues;
        isPrepared = true;
    }
    const std::vector<PluginManager::ReadinessMessage> &messages = prepared.messages;
    if (messages.empty() && !ready) {
        // The plugins became unusable with the program since they were last checked
        validatePluginSelection();
        emit completeChanged();
        QMessageBox::critical(this, tr("Plugins Can't Be Used"), tr("The plugins can't be used as things are."));
        return false;
    }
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
                     coreMessageText(message.text).toHtmlEscaped());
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
    PluginManager::ValidationResult result = pluginManager->validateSelection(getSelectedPluginPaths(), false);

    // Update UI based on validation result
    if (!result.valid) {
        warningText->setText(warningHtml(coreMessageText(result.errorMessage)));
        warningText->show();
        return;
    }

    // Such as for a SEMPQ without an MPQ
    if (pluginRequired && pluginRequired() && getSelectedPluginPaths().empty()) {
        warningText->setText(warningHtml(tr("No MPQ specified. At least one MPQ or one plugin must be selected.")));
        warningText->show();
        return;
    }

    warningText->hide();
}

void PluginPage::updateCompatibility(bool askPlugins)
{
    // Players of a SEMPQ may have another version of the game than this one, if
    // any, so only the games the plugins are for are checked then
    const PluginManager::ReadinessInput input = readinessInput ? readinessInput() : PluginManager::ReadinessInput();
    const std::string program = mode == Mode::SEMPQ ? std::string() : input.targetPath;

    const bool bBlocked = pluginListWidget->blockSignals(true);
    for (int i = 0; i < pluginListWidget->count(); ++i) {
        QListWidgetItem *item = pluginListWidget->item(i);
        const QString baseText = item->data(BaseTextRole).toString();
        if (baseText.isEmpty()) {
            continue;  // It didn't load
        }

        // Plugins aren't run only to show the page: a new-style plugin is asked once it's used, and an old-style one is loaded already
        const PluginManager::Compatibility compatibility = pluginManager->checkCompatibility(
            pluginKey(item->data(Qt::UserRole).toString()), input.gamesItMayBe(), program, askPlugins && item->checkState() == Qt::Checked);
        const bool bWasIncompatible = item->data(WantedRole).isValid();
        if (!compatibility.compatible) {
            if (!bWasIncompatible) {
                item->setData(WantedRole, item->checkState() == Qt::Checked);
            }
            QStringList games;
            for (const std::string &game : compatibility.otherGames) {
                games << QString::fromStdString(game);
            }
            const QString reason = compatibility.refusesProgram
                ? tr("can't be used with this program") : tr("only for %1").arg(games.join(", "));
            item->setText(tr("%1 - %2", "A plugin, and why it can't be used").arg(baseText, reason));
            item->setCheckState(Qt::Unchecked);
            // Still selectable, so it can be removed
            item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
            item->setForeground(palette().brush(QPalette::Disabled, QPalette::Text));
        } else if (bWasIncompatible) {
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(item->data(WantedRole).toBool() ? Qt::Checked : Qt::Unchecked);
            item->setData(WantedRole, QVariant());
            item->setText(baseText);
            item->setData(Qt::ForegroundRole, QVariant());
        }
    }
    pluginListWidget->blockSignals(bBlocked);
}

void PluginPage::onItemChanged(QListWidgetItem *item)
{
    Q_UNUSED(item);
    updateCompatibility();
    validatePluginSelection();
    emit completeChanged();
    saveSettings();  // Save whenever items change (check state, etc.)
}

bool PluginPage::addPlugin(const QString &path, bool showMessages)
{
    // A plugin that's already listed isn't added again. When the user adds it, it's ticked, and one that crashed MPQDraft is tried again.
    for (int i = 0; i < pluginListWidget->count(); ++i) {
        QListWidgetItem *item = pluginListWidget->item(i);
        if (showMessages && item->data(CrashedRole).toBool() && isSamePath(item->data(Qt::UserRole).toString(), path)) {
            forgetCrash(path);
            const int row = pluginListWidget->row(item);
            delete item;
            const bool added = addPlugin(path, showMessages);
            if (added) {
                pluginListWidget->insertItem(row, pluginListWidget->takeItem(pluginListWidget->count() - 1));
                pluginListWidget->setCurrentRow(row);
            }
            return added;
        }
        if (isSamePath(item->data(Qt::UserRole).toString(), path)) {
            if (showMessages && (item->flags() & Qt::ItemIsUserCheckable)) {
                item->setCheckState(Qt::Checked);
                pluginListWidget->setCurrentItem(item);
            }
            return true;
        }
    }

    // Delegate plugin loading to PluginManager
    std::string stdPath;
    QString errorText;
    bool success = toAnsiPath(path, stdPath);
    if (success) {
        CoreMessage errorMessage;
        noteLoading(path);
        success = pluginManager->addPlugin(stdPath, errorMessage);
        noteLoading(QString());
        errorText = coreMessageText(errorMessage);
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

    // The name, its version and its file, so two versions of a plugin can be told apart.
    // Plugins' text is always UTF-8.
    QString displayName = QString::fromStdString(info->strPluginName);
    if (displayName.isEmpty()) {
        displayName = QFileInfo(path).fileName();
    } else {
        if (!info->description.version.empty()) {
            displayName = tr("%1 %2", "A plugin's name and version").arg(displayName, QString::fromStdString(info->description.version));
        }
        displayName = tr("%1 (%2)", "A plugin and its file name").arg(displayName, QFileInfo(path).fileName());
    }
    QStringList tooltip;
    if (!info->description.author.empty()) {
        tooltip << tr("By %1").arg(QString::fromStdString(info->description.author));
    }
    if (!info->description.description.empty()) {
        tooltip << QString::fromStdString(info->description.description);
    }
    tooltip << QDir::toNativeSeparators(path);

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
    item->setData(BaseTextRole, displayName);
    item->setIcon(QIcon(":/icons/plugin.svg"));
    // Qt would show text that looks like HTML as HTML, so plugins' text is escaped
    for (QString &line : tooltip) {
        line = line.toHtmlEscaped();
    }
    item->setToolTip("<qt>" + tooltip.join("<br>") + "</qt>");

    if (showMessages) {
        pluginListWidget->setCurrentItem(item);
    }

    return true;
}

void PluginPage::addCrashedPlugin(const QString &path, bool checked)
{
    for (int i = 0; i < pluginListWidget->count(); ++i) {
        if (isSamePath(pluginListWidget->item(i)->data(Qt::UserRole).toString(), path)) {
            return;
        }
    }

    QListWidgetItem *item = new QListWidgetItem(tr("%1 (crashed MPQDraft when it was loaded)").arg(QFileInfo(path).fileName()), pluginListWidget);
    item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
    item->setData(Qt::UserRole, path);
    item->setData(WantedRole, checked);
    item->setData(CrashedRole, true);
    item->setForeground(Qt::red);
    item->setIcon(QIcon(":/icons/plugin.svg"));
    item->setToolTip("<qt>" + (tr("It isn't loaded again unless it's added again.") + "<br>" + QDir::toNativeSeparators(path).toHtmlEscaped()) + "</qt>");
}

void PluginPage::addMissingPlugin(const QString &path, bool checked)
{
    // The page loads its settings each time it's shown
    for (int i = 0; i < pluginListWidget->count(); ++i) {
        if (isSamePath(pluginListWidget->item(i)->data(Qt::UserRole).toString(), path)) {
            pluginListWidget->item(i)->setData(WantedRole, checked);
            return;
        }
    }

    QListWidgetItem *item = new QListWidgetItem(tr("%1 (not found)").arg(QFileInfo(path).fileName()), pluginListWidget);
    item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
    item->setData(Qt::UserRole, path);
    item->setData(WantedRole, checked);
    item->setForeground(Qt::red);
    item->setIcon(QIcon(":/icons/plugin.svg"));
    item->setToolTip("<qt>" + QDir::toNativeSeparators(path).toHtmlEscaped() + "</qt>");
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

    if (!fileNames.isEmpty()) {
        addPlugins(fileNames);
    }
}

void PluginPage::addPlugins(const QStringList &paths)
{
    for (const QString &path : paths) {
        addPlugin(path, true);  // Show messages and tick it
    }

    saveSettings();
}

void PluginPage::onRemoveClicked()
{
    QList<QListWidgetItem*> selectedItems = pluginListWidget->selectedItems();

    for (QListWidgetItem *item : selectedItems) {
        QString pluginPath = item->data(Qt::UserRole).toString();

        // Delegate removal to PluginManager
        pluginManager->removePlugin(pluginKey(pluginPath));
        forgetCrash(pluginPath);

        // Remove from list widget
        delete item;
    }

    validatePluginSelection();
    saveSettings();  // Save after removing plugins
    emit completeChanged();
}

void PluginPage::onConfigureClicked()
{
    // The one selected plugin, which enables the button, and needn't be the current one
    const QList<QListWidgetItem*> selectedItems = pluginListWidget->selectedItems();
    if (selectedItems.size() != 1) {
        return;
    }
    QListWidgetItem *currentItem = selectedItems.first();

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
                        problems << coreMessageText(message.text);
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
        // The selected one, which needn't be the current one
        QListWidgetItem *item = pluginListWidget->selectedItems().first();
        QString pluginPath = item->data(Qt::UserRole).toString();
        // Only enable if the plugin loaded successfully
        enableConfigure = pluginManager->isPluginLoaded(pluginKey(pluginPath));
    }
    configureButton->setEnabled(enableConfigure);
    updateSettingsSummary();
}
