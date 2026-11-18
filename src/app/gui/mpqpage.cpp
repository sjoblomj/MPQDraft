/*
    MPQSelectionPage - The patch wizard's page for choosing the MPQs to load
*/

#include "mpqpage.h"
#include "../../dll/PatcherLimits.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QFileInfo>
#include <QDir>
#include <QIcon>
#include <QSettings>

//=============================================================================
// Page 2: MPQ Selection
//=============================================================================
MPQSelectionPage::MPQSelectionPage(QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("Select MPQ Files"));
    setSubTitle(tr("Add MPQ files to load. Files are loaded in order (files higher up have higher priority)."));
    setPixmap(
            QWizard::LogoPixmap,
            QPixmap(":/icons/mpq.svg").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation)
    );

    QVBoxLayout *mainLayout = new QVBoxLayout(this);

    // Warning label at top
    warningLabel = new QLabel(this);
    warningLabel->setWordWrap(true);
    warningLabel->hide();
    mainLayout->addWidget(warningLabel);

    // Horizontal layout for the list and buttons
    QHBoxLayout *contentLayout = new QHBoxLayout();

    // MPQ list
    mpqListWidget = new QListWidget(this);
    mpqListWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);
    mpqListWidget->setDragDropMode(QAbstractItemView::InternalMove);
    mpqListWidget->setDefaultDropAction(Qt::MoveAction);
    connect(mpqListWidget, &QListWidget::itemChanged, this, &MPQSelectionPage::onItemChanged);
    connect(mpqListWidget, &QListWidget::itemSelectionChanged, this, &MPQSelectionPage::onSelectionChanged);
    contentLayout->addWidget(mpqListWidget);

    // Buttons
    QVBoxLayout *buttonLayout = new QVBoxLayout();
    addButton = new QPushButton(tr("Add &MPQs..."), this);
    addFolderButton = new QPushButton(tr("Add &Folder..."), this);
    removeButton = new QPushButton(tr("&Remove"), this);
    moveUpButton = new QPushButton(tr("Move &Up"), this);
    moveDownButton = new QPushButton(tr("Move &Down"), this);

    // Initially disable buttons that require selection
    removeButton->setEnabled(false);
    moveUpButton->setEnabled(false);
    moveDownButton->setEnabled(false);

    connect(addButton, &QPushButton::clicked, this, &MPQSelectionPage::onAddClicked);
    connect(addFolderButton, &QPushButton::clicked, this, &MPQSelectionPage::onAddFolderClicked);
    connect(removeButton, &QPushButton::clicked, this, &MPQSelectionPage::onRemoveClicked);
    connect(moveUpButton, &QPushButton::clicked, this, &MPQSelectionPage::onMoveUpClicked);
    connect(moveDownButton, &QPushButton::clicked, this, &MPQSelectionPage::onMoveDownClicked);

    buttonLayout->addWidget(addButton);
    buttonLayout->addWidget(addFolderButton);
    buttonLayout->addWidget(removeButton);
    buttonLayout->addSpacing(20);
    buttonLayout->addWidget(moveUpButton);
    buttonLayout->addWidget(moveDownButton);
    buttonLayout->addStretch();

    contentLayout->addLayout(buttonLayout);
    mainLayout->addLayout(contentLayout);
}

QStringList MPQSelectionPage::getSelectedMPQs() const
{
    QStringList mpqs;
    for (int i = 0; i < mpqListWidget->count(); ++i) {
        QListWidgetItem *item = mpqListWidget->item(i);
        if (item->checkState() == Qt::Checked) {
            mpqs.append(item->text());
        }
    }
    return mpqs;
}

bool MPQSelectionPage::isComplete() const
{
    // Page is complete if we don't have too many MPQs selected, and they all exist.
    // The game would otherwise start without part of the mod.
    const QStringList selected = getSelectedMPQs();
    for (const QString &mpq : selected) {
        if (!QFileInfo::exists(mpq)) {
            return false;
        }
    }
    return selected.count() <= MAX_PATCH_MPQS;
}

bool MPQSelectionPage::validatePage()
{
    // If there are items but none are checked, warn the user
    if (mpqListWidget->count() > 0 && getSelectedMPQs().isEmpty()) {
        QMessageBox::StandardButton reply = QMessageBox::question(
            this,
            tr("No MPQs Selected"),
            tr("You have MPQ files in the list, but none are selected (checked). "
            "Do you want to proceed without any MPQ files?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No
        );

        return reply == QMessageBox::Yes;
    }

    return true;
}

void MPQSelectionPage::initializePage()
{
    loadSettings();
    // Explains at once why Next may be disabled
    validateMPQList();
    QWizardPage::initializePage();
}

void MPQSelectionPage::cleanupPage()
{
    QWizardPage::cleanupPage();
}

void MPQSelectionPage::saveSettings()
{
    QSettings settings;
    settings.beginGroup("PatchWizard/MPQ");

    // Save the last MPQ directory
    settings.setValue("lastDirectory", lastMPQDirectory);

    // Clear old MPQ entries first
    settings.remove("mpqs");

    // Save the MPQ list with checked state (manual index management)
    settings.beginGroup("mpqs");
    for (int i = 0; i < mpqListWidget->count(); ++i) {
        settings.beginGroup(QString::number(i));
        QListWidgetItem *item = mpqListWidget->item(i);
        settings.setValue("path", item->text());
        settings.setValue("checked", item->checkState() == Qt::Checked);
        settings.endGroup();
    }
    settings.endGroup();

    settings.endGroup();
}

void MPQSelectionPage::loadSettings()
{
    QSettings settings;
    settings.beginGroup("PatchWizard/MPQ");

    // Block signals while loading to avoid triggering saves
    mpqListWidget->blockSignals(true);

    // Restore last MPQ directory
    lastMPQDirectory = settings.value("lastDirectory", QDir::currentPath()).toString();

    // Restore MPQ list (manual index management)
    settings.beginGroup("mpqs");
    int i = 0;
    while (true) {
        settings.beginGroup(QString::number(i));
        if (!settings.contains("path")) {
            settings.endGroup();
            break;
        }

        QString path = settings.value("path").toString();
        bool checked = settings.value("checked", true).toBool();
        settings.endGroup();

        // Even if the file doesn't exist now, as it may be on a drive that isn't there
        addMPQFile(path, checked);

        ++i;
    }
    settings.endGroup();

    // Unblock signals
    mpqListWidget->blockSignals(false);

    settings.endGroup();
}

void MPQSelectionPage::validateMPQList()
{
    int mpqCount = mpqListWidget->count();
    int checkedCount = 0;

    // Count checked MPQs and check for missing files
    QStringList missingFiles, missingTicked;
    for (int i = 0; i < mpqCount; ++i) {
        QListWidgetItem *item = mpqListWidget->item(i);
        QString mpqPath = item->text();
        QFileInfo fileInfo(mpqPath);

        if (item->checkState() == Qt::Checked) {
            checkedCount++;
        }

        if (!fileInfo.exists()) {
            missingFiles.append(QFileInfo(mpqPath).fileName());
            if (item->checkState() == Qt::Checked) {
                missingTicked.append(QFileInfo(mpqPath).fileName());
            }
            item->setForeground(Qt::red);
            item->setToolTip(tr("File does not exist"));
        } else {
            item->setForeground(QColor());
            item->setToolTip("");
        }
    }

    // Check if too many checked MPQs
    if (checkedCount > MAX_PATCH_MPQS) {
        warningLabel->setText(tr("<font color='#d32f2f'><b>Warning:</b> Too many MPQ files selected (%1/%2). "
                                     "Please uncheck some files.</font>")
                            .arg(checkedCount).arg(MAX_PATCH_MPQS));
        warningLabel->show();
        return;
    }

    if (!missingTicked.isEmpty()) {
        warningLabel->setText(tr("<font color='#d32f2f'><b>Warning:</b> Some ticked MPQ files do not exist: %1. "
                                 "Untick or remove them to continue.</font>")
                            .arg(missingTicked.join(", ").toHtmlEscaped()));
        warningLabel->show();
    } else if (!missingFiles.isEmpty()) {
        warningLabel->setText(tr("<font color='#d32f2f'><b>Warning:</b> Some MPQ files do not exist: %1</font>")
                            .arg(missingFiles.join(", ")));
        warningLabel->show();
    } else {
        warningLabel->hide();
    }
}

void MPQSelectionPage::onItemChanged()
{
    validateMPQList();
    emit completeChanged();
    saveSettings();  // Save whenever items change (check state, order, etc.)
}

void MPQSelectionPage::addMPQFile(const QString &fileName, bool checked)
{
    // Don't add duplicates - silently filter them out
    for (int i = 0; i < mpqListWidget->count(); ++i) {
        if (mpqListWidget->item(i)->text() == fileName) {
            return;  // Already in the list
        }
    }

    QListWidgetItem *item = new QListWidgetItem(fileName);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);

    // Add MPQ icon
    QIcon mpqIcon(":/icons/mpq.svg");
    item->setIcon(mpqIcon);

    mpqListWidget->addItem(item);
}

void MPQSelectionPage::onAddClicked()
{
    // Use the last directory if available
    QString startDir = lastMPQDirectory.isEmpty() ? QDir::currentPath() : lastMPQDirectory;

    QStringList fileNames = QFileDialog::getOpenFileNames(
        this,
        tr("Select MPQ Files"),
        startDir,
        tr("MPQ Archives (*.mpq);;All Files (*.*)")
    );

    // Save the directory for next time
    if (!fileNames.isEmpty()) {
        lastMPQDirectory = QFileInfo(fileNames.first()).absolutePath();
    }

    // Clear selection before adding new items
    mpqListWidget->clearSelection();

    for (const QString &fileName : fileNames) {
        int oldCount = mpqListWidget->count();
        addMPQFile(fileName, true);  // Add as checked

        // Select the newly added item (if it was actually added)
        if (mpqListWidget->count() > oldCount) {
            mpqListWidget->item(mpqListWidget->count() - 1)->setSelected(true);
        }
    }

    validateMPQList();
    saveSettings();  // Save after adding MPQs
}

void MPQSelectionPage::onAddFolderClicked()
{
    // Use the last directory if available
    QString startDir = lastMPQDirectory.isEmpty() ? QDir::currentPath() : lastMPQDirectory;

    QString folderPath = QFileDialog::getExistingDirectory(
        this,
        tr("Select Folder Containing MPQ Files"),
        startDir,
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks
    );

    if (folderPath.isEmpty()) {
        return;  // User cancelled
    }

    // Save the directory for next time
    lastMPQDirectory = folderPath;

    // Find all MPQ files in the selected folder
    QDir dir(folderPath);
    QStringList mpqFiles = dir.entryList(QStringList() << "*.mpq" << "*.MPQ", QDir::Files);

    // Clear selection before adding new items
    mpqListWidget->clearSelection();

    for (const QString &fileName : mpqFiles) {
        QString fullPath = dir.absoluteFilePath(fileName);
        int oldCount = mpqListWidget->count();
        addMPQFile(fullPath, false);  // Add as unchecked

        // Select the newly added item (if it was actually added)
        if (mpqListWidget->count() > oldCount) {
            mpqListWidget->item(mpqListWidget->count() - 1)->setSelected(true);
        }
    }

    validateMPQList();
    saveSettings();  // Save after adding folder
}

void MPQSelectionPage::onRemoveClicked()
{
    QList<QListWidgetItem*> selected = mpqListWidget->selectedItems();
    for (QListWidgetItem *item : selected) {
        delete item;
    }
    saveSettings();  // Save after removing MPQs
    validateMPQList();
}

void MPQSelectionPage::onMoveUpClicked()
{
    int currentRow = mpqListWidget->currentRow();
    if (currentRow > 0) {
        QListWidgetItem *item = mpqListWidget->takeItem(currentRow);
        mpqListWidget->insertItem(currentRow - 1, item);
        mpqListWidget->setCurrentRow(currentRow - 1);
        saveSettings();  // Save after reordering
    }
}

void MPQSelectionPage::onMoveDownClicked()
{
    int currentRow = mpqListWidget->currentRow();
    if (currentRow >= 0 && currentRow < mpqListWidget->count() - 1) {
        QListWidgetItem *item = mpqListWidget->takeItem(currentRow);
        mpqListWidget->insertItem(currentRow + 1, item);
        mpqListWidget->setCurrentRow(currentRow + 1);
        saveSettings();  // Save after reordering
    }
}

void MPQSelectionPage::onSelectionChanged()
{
    int selectedCount = mpqListWidget->selectedItems().count();

    // Remove button: enabled if 1 or more items selected
    removeButton->setEnabled(selectedCount >= 1);

    // Move Up/Down buttons: enabled only if exactly 1 item selected
    moveUpButton  ->setEnabled(selectedCount == 1);
    moveDownButton->setEnabled(selectedCount == 1);
}
