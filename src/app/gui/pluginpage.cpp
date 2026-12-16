/*
    PluginPage - Plugin selection and configuration page

    This page is shared by both the Patch Wizard and SEMPQ Wizard.
    It allows users to:
    - Browse for plugins
    - Select which plugins to use
    - Configure individual plugins
*/

#include "app/gui/pluginpage.h"
#include "app/gui/helpers/appsettings.h"
#include "app/gui/helpers/pluginitemdelegate.h"
#include "app/gui/pluginsettingsdialog.h"
#include "app/gui/helpers/coremessagetext.h"
#include "app/gui/helpers/pluginmessages.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QDir>
#include <QLabel>
#include <QFileInfo>
#include <QIcon>
#include <QSignalBlocker>
#include <algorithm>
#include <functional>

PluginPage::PluginPage(Mode mode, QWidget *parent)
    : QWizardPage(parent),
      mode(mode),
      plugins(mode == Mode::SEMPQ)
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
    pluginListWidget->setIconSize(QSize(32, 32));
    pluginListWidget->setItemDelegate(new PluginItemDelegate(pluginListWidget));
    // Which also has the list lay its rows out again when its width changes
    pluginListWidget->setWordWrap(true);
    pluginListWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // Rows are tall, and needn't be equally so
    pluginListWidget->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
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

    // The SEMPQ wizard makes the SEMPQ once the user goes on from here, which
    // can't be gone back from. The patch wizard starts the game.
    if (mode == Mode::SEMPQ) {
        setCommitPage(true);
        setButtonText(QWizard::CommitButton, tr("Create &SEMPQ"));
    } else {
        setButtonText(QWizard::FinishButton, tr("&Launch"));
    }
}

void PluginPage::updateSettingsSummary()
{
    QListWidgetItem *item = pluginListWidget->selectedItems().count() == 1 ? pluginListWidget->selectedItems().first() : nullptr;
    const PluginInfo *info = item ? plugins.info(pathOf(item)) : nullptr;
    if (!info || info->description.settings.empty()) {
        settingsSummary->hide();
        return;
    }

    const PluginManager::SettingValues values = plugins.settingValues(pathOf(item));
    QStringList parts;
    for (const PluginSetting &setting : info->description.settings) {
        auto given = values.find(setting.name);
        const std::string value = given == values.end() ? setting.defaultValue : given->second;
        parts << tr("%1: %2").arg(QString::fromStdString(setting.label), PluginSettingsDialog::displayValue(setting, value));
    }
    settingsSummary->setText(tr("Settings: %1").arg(parts.join("; ")));
    settingsSummary->show();
}

bool PluginPage::isPluginMissing() const
{
    return pluginRequired && pluginRequired() && plugins.tickedPaths().empty();
}

bool PluginPage::isComplete() const
{
    return plugins.problem().empty() && !isPluginMissing();
}

AppSettings::Wizard PluginPage::settingsWizard() const
{
    return mode == Mode::SEMPQ ? AppSettings::Wizard::SEMPQ : AppSettings::Wizard::Patch;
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

    // The game may have changed since the page was last shown
    plugins.updateCompatibility();
    drawList();
    updateWarning();

    QWizardPage::initializePage();
}

void PluginPage::saveSettings()
{
    AppSettings::PluginPage page;
    page.lastDirectory = lastPluginDirectory;
    page.plugins = plugins.entries();
    AppSettings::setPluginPage(settingsWizard(), page);
}

void PluginPage::loadSettings()
{
    const AppSettings::PluginPage page = AppSettings::pluginPage(settingsWizard());
    lastPluginDirectory = page.lastDirectory;
    plugins.restore(page.plugins);
    drawList();
}

bool PluginPage::validatePage()
{
    const PluginSelection::Outcome outcome = plugins.prepare();
    drawList();
    if (outcome.state != PluginSelection::Outcome::Ready && outcome.state != PluginSelection::Outcome::Warned) {
        updateWarning();
        emit completeChanged();
    }
    // Such as too many plugins once their own files are counted
    if (outcome.state == PluginSelection::Outcome::Failed && !outcome.isOnePluginsError) {
        showWarning(outcome.error);
        return false;
    }
    return confirmPlugins(this, outcome, true);
}

void PluginPage::showWarning(const QString &text)
{
    warningText->setText(QString("<font color='#d32f2f'><b>%1</b> %2</font>").arg(tr("Warning:"), text.toHtmlEscaped()));
    warningText->show();
}

void PluginPage::updateWarning()
{
    const CoreMessage problem = plugins.problem();
    if (!problem.empty()) {
        showWarning(coreMessageText(problem));
    } else if (isPluginMissing()) {
        showWarning(tr("No MPQ specified. At least one MPQ or one plugin must be selected."));
    } else {
        warningText->hide();
    }
}

void PluginPage::onItemChanged(QListWidgetItem *item)
{
    const int row = pluginListWidget->row(item);
    if (row >= 0 && row < plugins.list().size() && plugins.list().at(row).isTickable()) {
        plugins.setWanted(row, item->checkState() == Qt::Checked);
    }
    plugins.updateCompatibility();
    drawList();
    updateWarning();
    emit completeChanged();
    saveSettings();  // Save whenever items change (check state, etc.)
}

QString PluginPage::pathOf(QListWidgetItem *item) const
{
    const int row = pluginListWidget->row(item);
    return row >= 0 && row < plugins.list().size() ? plugins.list().at(row).path : QString();
}

void PluginPage::drawList()
{
    const QSignalBlocker blocker(pluginListWidget);
    while (pluginListWidget->count() < plugins.list().size()) {
        new QListWidgetItem(pluginListWidget);
    }

    const QIcon icon(":/icons/plugin.svg");
    const QIcon oldStyleIcon(":/icons/plugin-old.svg");
    const auto withDetails = [](const QString &heading, const PluginList::Row &row) {
        return row.details.isEmpty() ? heading : heading + "\n" + row.details;
    };

    for (int i = 0; i < plugins.list().size(); ++i) {
        const PluginList::Row &row = plugins.list().at(i);
        QListWidgetItem *item = pluginListWidget->item(i);
        const QString fileName = QFileInfo(row.path).fileName();
        const QString nativePath = QDir::toNativeSeparators(row.path).toHtmlEscaped();
        item->setData(Qt::UserRole, row.path);
        item->setData(PluginItemDelegate::BoldLengthRole, row.name.length());
        item->setData(PluginItemDelegate::RedLengthRole, 0);
        item->setIcon(row.oldStyle ? oldStyleIcon : icon);
        item->setToolTip("<qt>" + nativePath + "</qt>");
        item->setFlags(row.isTickable() ? item->flags() | Qt::ItemIsUserCheckable : item->flags() & ~Qt::ItemIsUserCheckable);
        // Only a plugin that loaded has a box to tick
        item->setData(Qt::CheckStateRole, QVariant());
        item->setData(Qt::ForegroundRole, QVariant());
        switch (row.state) {
        case PluginList::State::Loaded:
            item->setText(withDetails(row.heading, row));
            item->setCheckState(row.wanted ? Qt::Checked : Qt::Unchecked);
            break;
        case PluginList::State::Incompatible: {
            // Still selectable, so it can be removed. All of it is grey but the reason, which is red.
            const QString heading = tr("%1 - %2", "A plugin, and why it can't be used").arg(row.heading, row.reason);
            item->setText(withDetails(heading, row));
            item->setData(PluginItemDelegate::RedStartRole, heading.lastIndexOf(row.reason));
            item->setData(PluginItemDelegate::RedLengthRole, row.reason.length());
            // With the plugin's own reason
            if (!row.refusal.isEmpty()) {
                item->setToolTip("<qt><b>" + plainHtml(row.refusal) + "</b><br>" + nativePath + "</qt>");
            }
            item->setCheckState(Qt::Unchecked);
            item->setForeground(palette().brush(QPalette::Disabled, QPalette::Text));
            break;
        }
        case PluginList::State::Failed:
            item->setText(tr("%1 (failed to load)").arg(fileName));
            item->setForeground(Qt::red);
            break;
        case PluginList::State::Missing:
            item->setText(tr("%1 (not found)").arg(fileName));
            item->setForeground(Qt::red);
            break;
        case PluginList::State::Crashed:
            item->setText(tr("%1 (crashed MPQDraft when it was loaded)").arg(fileName));
            item->setToolTip("<qt>" + tr("It isn't loaded again unless it's added again.") + "<br>" + nativePath + "</qt>");
            item->setForeground(Qt::red);
            break;
        }
    }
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
        QString error;
        const bool added = plugins.add(path, error);
        drawList();
        pluginListWidget->setCurrentRow(plugins.list().find(path));
        if (!added) {
            showPluginLoadError(this, path, error);
        }
    }

    saveSettings();
}

void PluginPage::onRemoveClicked()
{
    // From the last, so the rows' numbers stay right
    QList<int> rows;
    for (QListWidgetItem *item : pluginListWidget->selectedItems()) {
        rows << pluginListWidget->row(item);
    }
    std::sort(rows.begin(), rows.end(), std::greater<int>());

    for (int row : rows) {
        plugins.remove(row);
        delete pluginListWidget->item(row);
    }

    updateWarning();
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
    const QString path = pathOf(selectedItems.first());

    // New-style plugins describe their settings, and MPQDraft shows them
    const PluginInfo *info = plugins.info(path);
    if (info && !info->description.id.empty()) {
        if (info->description.settings.empty()) {
            QMessageBox::information(this, tr("No Settings"), tr("This plugin has no settings."));
            return;
        }
        PluginSettingsDialog dialog(QString::fromStdString(info->strPluginName), info->description.settings, plugins.settingValues(path),
            [this, path](const PluginManager::SettingValues &values) { return plugins.settingsProblem(path, values); }, this);
        if (dialog.exec() == QDialog::Accepted) {
            plugins.setSettingValues(path, dialog.values());
            saveSettings();
            updateSettingsSummary();
        }
        return;
    }

    // The wizard's own window, as the page's winId() would make the page, and every widget above it, native windows
    if (!plugins.configure(path, (void*)window()->winId())) {
        QMessageBox::warning(this, tr("Configuration Failed"),
                           tr("Failed to configure the plugin."));
    }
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
        const QString pluginPath = pathOf(item);
        // Only enable if the plugin loaded successfully
        enableConfigure = plugins.info(pluginPath) != nullptr;
    }
    configureButton->setEnabled(enableConfigure);
    updateSettingsSummary();
}
