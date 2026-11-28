/*
    MPQSelectionPage - The patch wizard's page for choosing the MPQs to load
*/

#include "app/gui/mpqpage.h"
#include "core/PatcherLimits.h"
#include "app/gui/helpers/mpqfiles.h"
#include "app/gui/helpers/samepath.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QFileInfo>
#include <QDir>
#include <QIcon>
#include <QSettings>
#include <QDropEvent>
#include <QHeaderView>
#include <QStyle>

//=============================================================================
// Page 2: MPQ Selection
//=============================================================================

// What an entry in the MPQ list is. Its full path is under Qt::UserRole.
static const int KIND_ROLE = Qt::UserRole + 1;
enum EntryKind { MPQ_ENTRY, FOLDER_ENTRY };

static QString entryPath(const QTreeWidgetItem *item)
{
    return item->data(0, Qt::UserRole).toString();
}

static bool isFolder(const QTreeWidgetItem *item)
{
    return item->data(0, KIND_ROLE).toInt() == FOLDER_ENTRY;
}

static QString nativePath(const QString &path)
{
    return QDir::toNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
}

// The index of an entry among those beside it, in or outside a folder
static int indexOf(const QTreeWidgetItem *item)
{
    return item->parent() ? item->parent()->indexOfChild(const_cast<QTreeWidgetItem *>(item))
                          : item->treeWidget()->indexOfTopLevelItem(const_cast<QTreeWidgetItem *>(item));
}

// Every MPQ entry, outside and in folders, in the order listed
static QList<QTreeWidgetItem *> mpqEntries(const QTreeWidget *tree)
{
    QList<QTreeWidgetItem *> result;
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = tree->topLevelItem(i);
        if (!isFolder(item)) {
            result << item;
        }
        for (int j = 0; j < item->childCount(); ++j) {
            result << item->child(j);
        }
    }
    return result;
}

static QTreeWidgetItem *newMPQEntry(const QString &path, bool inFolder, Qt::CheckState state)
{
    QTreeWidgetItem *item = new QTreeWidgetItem();
    item->setText(0, inFolder ? QFileInfo(path).fileName() : path);
    item->setData(0, Qt::UserRole, path);
    item->setData(0, KIND_ROLE, MPQ_ENTRY);
    item->setFlags((item->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsAutoTristate);
    item->setCheckState(0, state);
    item->setIcon(0, QIcon(":/icons/mpq.svg"));
    return item;
}

// A folder's entries for its MPQs: those it had in the order they had, then
// any new ones by name, unticked
static void fillFolder(QTreeWidgetItem *folder, const QList<QPair<QString, bool>> &remembered)
{
    QStringList onDisk;
    for (const QString &path : mpqFilesInFolder(entryPath(folder))) {
        onDisk << QDir::toNativeSeparators(path);
    }

    for (const auto &entry : remembered) {
        for (int i = 0; i < onDisk.size(); ++i) {
            if (isSamePath(onDisk[i], entry.first)) {
                folder->addChild(newMPQEntry(onDisk.takeAt(i), true, entry.second ? Qt::Checked : Qt::Unchecked));
                break;
            }
        }
    }
    for (const QString &path : onDisk) {
        folder->addChild(newMPQEntry(path, true, Qt::Unchecked));
    }
}

void MPQTreeWidget::dropEvent(QDropEvent *event)
{
    // The view only lets its own entries be dragged onto it
    QTreeWidgetItem *target = itemAt(event->pos());
    QTreeWidgetItem *parent = nullptr;
    int row = topLevelItemCount();
    if (target) {
        switch (dropIndicatorPosition()) {
        case AboveItem:
            parent = target->parent();
            row = indexOf(target);
            break;
        case BelowItem:
            parent = target->parent();
            row = indexOf(target) + 1;
            break;
        case OnItem:
            if (isFolder(target)) {
                parent = target;
                row = target->childCount();
            } else {
                parent = target->parent();
                row = indexOf(target) + 1;
            }
            break;
        case OnViewport:
            break;
        }
    }

    // The page has put the entries where they go. A drop that ends as a move
    // would make the view delete them, as they're selected, and copying isn't
    // allowed in a list that only moves. Ignoring the drop leaves them be.
    event->setDropAction(Qt::IgnoreAction);
    event->accept();
    if (dropped) {
        dropped(parent, row);
    }
}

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
    mpqListWidget = new MPQTreeWidget(this);
    mpqListWidget->setObjectName("mpqListWidget");
    mpqListWidget->setHeaderHidden(true);
    mpqListWidget->setColumnCount(1);
    // Long paths scroll sideways, as in a list, instead of being cut short
    mpqListWidget->header()->setStretchLastSection(false);
    mpqListWidget->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    mpqListWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);
    mpqListWidget->setDragDropMode(QAbstractItemView::InternalMove);
    mpqListWidget->setDefaultDropAction(Qt::MoveAction);
    mpqListWidget->dropped = [this](QTreeWidgetItem *parent, int row) { onDropped(parent, row); };
    connect(mpqListWidget, &QTreeWidget::itemChanged, this, &MPQSelectionPage::onItemChanged);
    connect(mpqListWidget, &QTreeWidget::itemSelectionChanged, this, &MPQSelectionPage::onSelectionChanged);
    contentLayout->addWidget(mpqListWidget);

    // Buttons
    QVBoxLayout *buttonLayout = new QVBoxLayout();
    addButton = new QPushButton(tr("Add &MPQs..."), this);
    addFolderButton = new QPushButton(tr("Add &Folder..."), this);
    removeButton = new QPushButton(tr("&Remove"), this);
    moveUpButton = new QPushButton(tr("Move &Up"), this);
    moveDownButton = new QPushButton(tr("Move &Down"), this);
    removeButton->setObjectName("removeMPQButton");
    moveUpButton->setObjectName("moveMPQUpButton");
    moveDownButton->setObjectName("moveMPQDownButton");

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
    for (QTreeWidgetItem *item : mpqEntries(mpqListWidget)) {
        // One listed outside its folder is loaded there instead
        if (item->checkState(0) == Qt::Checked
                && (!item->parent() || !listedOutsideFolders(entryPath(item)))) {
            mpqs.append(entryPath(item));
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
    if (!mpqEntries(mpqListWidget).isEmpty() && getSelectedMPQs().isEmpty()) {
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

void MPQSelectionPage::setFilesToAdd(const QStringList &paths)
{
    filesToAdd = paths;
}

void MPQSelectionPage::setFoldersToAdd(const QStringList &folders)
{
    foldersToAdd = folders;
}

void MPQSelectionPage::initializePage()
{
    loadSettings();

    // Add the dropped files after the remembered ones, ticked, as the Add button does
    if (!filesToAdd.isEmpty()) {
        addMPQs(filesToAdd);
        filesToAdd.clear();
    }

    // Then dropped folders, as the Add Folder button does
    for (const QString &folder : foldersToAdd) {
        addFolder(folder);
    }
    foldersToAdd.clear();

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

    // Save the MPQ list with checked state (manual index management). A
    // folder keeps its MPQs' order and checked state.
    settings.beginGroup("mpqs");
    for (int i = 0; i < mpqListWidget->topLevelItemCount(); ++i) {
        settings.beginGroup(QString::number(i));
        QTreeWidgetItem *item = mpqListWidget->topLevelItem(i);
        settings.setValue("path", entryPath(item));
        if (isFolder(item)) {
            settings.setValue("folder", true);
            settings.beginGroup("files");
            for (int j = 0; j < item->childCount(); ++j) {
                settings.beginGroup(QString::number(j));
                settings.setValue("path", entryPath(item->child(j)));
                settings.setValue("checked", item->child(j)->checkState(0) == Qt::Checked);
                settings.endGroup();
            }
            settings.endGroup();
        } else {
            settings.setValue("checked", item->checkState(0) == Qt::Checked);
        }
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
    mpqListWidget->clear();

    // Restore last MPQ directory
    lastMPQDirectory = settings.value("lastDirectory", QDir::currentPath()).toString();

    // Restore MPQ list (manual index management)
    settings.beginGroup("mpqs");
    for (int i = 0; ; ++i) {
        settings.beginGroup(QString::number(i));
        if (!settings.contains("path")) {
            settings.endGroup();
            break;
        }

        const QString path = settings.value("path").toString();
        if (settings.value("folder", false).toBool()) {
            QList<QPair<QString, bool>> remembered;
            settings.beginGroup("files");
            for (int j = 0; settings.contains(QString::number(j) + "/path"); ++j) {
                remembered << qMakePair(settings.value(QString::number(j) + "/path").toString(),
                                        settings.value(QString::number(j) + "/checked", false).toBool());
            }
            settings.endGroup();

            // A missing folder stays, as it may come back
            if (!listedFolder(path)) {
                addFolder(path);
                QTreeWidgetItem *folder = listedFolder(path);
                qDeleteAll(folder->takeChildren());
                fillFolder(folder, remembered);
            }
        } else {
            // Even if the file doesn't exist now, as it may be on a drive that isn't there
            addMPQFile(path, settings.value("checked", true).toBool());
        }
        settings.endGroup();
    }
    settings.endGroup();

    // An MPQ listed both in and outside a folder is ticked as it is outside
    for (int i = 0; i < mpqListWidget->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = mpqListWidget->topLevelItem(i);
        if (!isFolder(item)) {
            setChecked(entryPath(item), item->checkState(0));
        }
    }

    // Unblock signals
    mpqListWidget->blockSignals(false);

    settings.endGroup();
    validateMPQList();
}

void MPQSelectionPage::validateMPQList()
{
    // Missing files and folders are shown in red
    QStringList missingFiles, missingTicked;
    QList<QTreeWidgetItem *> entries = mpqEntries(mpqListWidget);
    for (int i = 0; i < mpqListWidget->topLevelItemCount(); ++i) {
        if (isFolder(mpqListWidget->topLevelItem(i))) {
            entries << mpqListWidget->topLevelItem(i);
        }
    }

    const bool wasBlocked = mpqListWidget->blockSignals(true);
    for (QTreeWidgetItem *item : entries) {
        const QFileInfo fileInfo(entryPath(item));
        const bool exists = isFolder(item) ? fileInfo.isDir() : fileInfo.exists();
        if (!exists) {
            missingFiles.append(fileInfo.fileName());
            if (!isFolder(item) && item->checkState(0) == Qt::Checked) {
                missingTicked.append(fileInfo.fileName());
            }
            item->setForeground(0, Qt::red);
            item->setToolTip(0, isFolder(item) ? tr("Folder does not exist") : tr("File does not exist"));
        } else {
            item->setForeground(0, QBrush());
            item->setToolTip(0, item->parent() ? entryPath(item) : QString());
        }
    }
    mpqListWidget->blockSignals(wasBlocked);

    // Check if too many checked MPQs
    const int checkedCount = getSelectedMPQs().count();
    if (checkedCount > MAX_PATCH_MPQS) {
        warningLabel->setText(tr("<font color='#d32f2f'><b>Warning:</b> Too many MPQ files selected (%1/%2). "
                                     "Please uncheck some files.</font>")
                            .arg(checkedCount).arg(MAX_PATCH_MPQS));
        warningLabel->show();
        return;
    }

    if (!missingTicked.isEmpty()) {
        missingTicked.removeDuplicates();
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

void MPQSelectionPage::onItemChanged(QTreeWidgetItem *item, int column)
{
    if (column != 0 || settingChecks) {
        return;
    }

    // An MPQ listed both in and outside a folder is ticked in both places
    if (!isFolder(item)) {
        setChecked(entryPath(item), item->checkState(0));
    }

    validateMPQList();
    emit completeChanged();
    saveSettings();  // Save whenever items change (check state, order, etc.)
}

void MPQSelectionPage::setChecked(const QString &path, Qt::CheckState state)
{
    settingChecks = true;
    for (QTreeWidgetItem *item : mpqEntries(mpqListWidget)) {
        if (isSamePath(entryPath(item), path) && item->checkState(0) != state) {
            item->setCheckState(0, state);
        }
    }
    settingChecks = false;
}

QTreeWidgetItem *MPQSelectionPage::listedFolder(const QString &folder) const
{
    for (int i = 0; i < mpqListWidget->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = mpqListWidget->topLevelItem(i);
        if (isFolder(item) && isSamePath(entryPath(item), folder)) {
            return item;
        }
    }
    return nullptr;
}

QTreeWidgetItem *MPQSelectionPage::listedOutsideFolders(const QString &path) const
{
    for (int i = 0; i < mpqListWidget->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = mpqListWidget->topLevelItem(i);
        if (!isFolder(item) && isSamePath(entryPath(item), path)) {
            return item;
        }
    }
    return nullptr;
}

QTreeWidgetItem *MPQSelectionPage::addMPQFile(const QString &fileName, bool checked)
{
    // An MPQ that's already listed isn't added again. Adding it ticked ticks it.
    // One that's only listed in a folder is listed outside it as well.
    QTreeWidgetItem *listed = listedOutsideFolders(fileName);
    if (!listed) {
        listed = newMPQEntry(QDir::toNativeSeparators(fileName), false, Qt::Unchecked);
        mpqListWidget->addTopLevelItem(listed);
        bool inAFolder = false;
        for (QTreeWidgetItem *item : mpqEntries(mpqListWidget)) {
            if (item->parent() && isSamePath(entryPath(item), fileName)) {
                inAFolder = true;
                setChecked(fileName, item->checkState(0));
                break;
            }
        }
        if (!inAFolder || checked) {
            setChecked(fileName, checked ? Qt::Checked : Qt::Unchecked);
        }
    } else if (checked) {
        setChecked(fileName, Qt::Checked);
    }
    return listed;
}

void MPQSelectionPage::addFolder(const QString &folder)
{
    const QString path = nativePath(folder);
    QTreeWidgetItem *item = listedFolder(path);
    if (!item) {
        item = new QTreeWidgetItem();
        item->setText(0, path);
        item->setData(0, Qt::UserRole, path);
        item->setData(0, KIND_ROLE, FOLDER_ENTRY);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
        item->setCheckState(0, Qt::Unchecked);
        item->setIcon(0, style()->standardIcon(QStyle::SP_DirIcon));
        fillFolder(item, {});

        const bool wasBlocked = mpqListWidget->blockSignals(true);
        mpqListWidget->addTopLevelItem(item);
        item->setExpanded(true);

        // Its MPQs that are listed already are ticked as they are
        for (int i = 0; i < item->childCount(); ++i) {
            if (QTreeWidgetItem *outside = listedOutsideFolders(entryPath(item->child(i)))) {
                item->child(i)->setCheckState(0, outside->checkState(0));
            }
        }
        mpqListWidget->blockSignals(wasBlocked);
    }

    if (!mpqListWidget->signalsBlocked()) {
        selectOnly(item);
        validateMPQList();
        emit completeChanged();
        saveSettings();
    }
}

void MPQSelectionPage::addMPQs(const QStringList &paths)
{
    // Select the added MPQs, so it's clear where they went
    mpqListWidget->clearSelection();
    for (const QString &path : paths) {
        addMPQFile(path, true)->setSelected(true);
    }

    validateMPQList();
    emit completeChanged();
    saveSettings();
}

void MPQSelectionPage::onAddClicked()
{
    // Use the last directory if available
    QString startDir = lastMPQDirectory.isEmpty() ? QDir::currentPath() : lastMPQDirectory;

    QStringList fileNames = QFileDialog::getOpenFileNames(
        this,
        tr("Select MPQ Files"),
        startDir,
        tr("MPQ Archives (*.mpq *.d2m);;All Files (*.*)")
    );

    // Save the directory for next time
    if (!fileNames.isEmpty()) {
        lastMPQDirectory = QFileInfo(fileNames.first()).absolutePath();
    }

    if (!fileNames.isEmpty()) {
        addMPQs(fileNames);
    }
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

    addFolder(folderPath);
}

void MPQSelectionPage::onRemoveClicked()
{
    // A folder's MPQs go with it, but copies of them outside it stay
    for (QTreeWidgetItem *item : mpqListWidget->selectedItems()) {
        if (!item->parent()) {
            delete item;
        }
    }
    saveSettings();  // Save after removing MPQs
    validateMPQList();
    emit completeChanged();
}

// Puts an entry at a row in a folder (parent), or outside folders (no parent).
// Folders only go outside folders. An MPQ in a folder stays there, and is
// listed outside it as well. Returns the entry where it was put.
QTreeWidgetItem *MPQSelectionPage::place(QTreeWidgetItem *item, QTreeWidgetItem *parent, int row)
{
    QTreeWidgetItem *folder = item->parent();
    if (parent && parent != folder) {
        // Only an MPQ's own folder can take it, so it goes after the folder
        row = mpqListWidget->indexOfTopLevelItem(parent) + 1;
        parent = nullptr;
    }

    if (folder && !parent) {
        QTreeWidgetItem *outside = listedOutsideFolders(entryPath(item));
        if (!outside) {
            QTreeWidgetItem *copy = newMPQEntry(entryPath(item), false, item->checkState(0));
            const bool wasBlocked = mpqListWidget->blockSignals(true);
            mpqListWidget->insertTopLevelItem(row, copy);
            mpqListWidget->blockSignals(wasBlocked);
            return copy;
        }
        item = outside;
    }

    const int from = indexOf(item);
    if (from == row || from + 1 == row) {
        return item;
    }
    if (from < row) {
        --row;
    }

    const bool wasBlocked = mpqListWidget->blockSignals(true);
    const bool expanded = item->isExpanded();
    if (parent) {
        parent->insertChild(row, parent->takeChild(from));
    } else {
        mpqListWidget->insertTopLevelItem(row, mpqListWidget->takeTopLevelItem(from));
    }
    item->setExpanded(expanded);
    mpqListWidget->blockSignals(wasBlocked);
    return item;
}

void MPQSelectionPage::selectOnly(QTreeWidgetItem *item)
{
    mpqListWidget->clearSelection();
    mpqListWidget->setCurrentItem(item);
    item->setSelected(true);
}

void MPQSelectionPage::onDropped(QTreeWidgetItem *parent, int row)
{
    // The dragged entries, in the order listed. Those in a dragged folder go with it.
    QList<QTreeWidgetItem *> dragged;
    for (int i = 0; i < mpqListWidget->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = mpqListWidget->topLevelItem(i);
        if (item->isSelected()) {
            dragged << item;
            continue;
        }
        for (int j = 0; j < item->childCount(); ++j) {
            if (item->child(j)->isSelected()) {
                dragged << item->child(j);
            }
        }
    }
    if (dragged.isEmpty()) {
        return;
    }

    mpqListWidget->clearSelection();
    for (QTreeWidgetItem *item : dragged) {
        QTreeWidgetItem *placed = place(item, parent, row);
        if (item == dragged.first()) {
            mpqListWidget->setCurrentItem(placed, 0, QItemSelectionModel::NoUpdate);
        }
        placed->setSelected(true);
        parent = placed->parent();
        row = indexOf(placed) + 1;
    }

    validateMPQList();
    emit completeChanged();
    saveSettings();
}

void MPQSelectionPage::onMoveUpClicked()
{
    // The one selected entry, which enables the button, and needn't be the current one
    const QList<QTreeWidgetItem *> selected = mpqListWidget->selectedItems();
    if (selected.size() != 1) {
        return;
    }
    QTreeWidgetItem *item = selected.first();

    // From the top of a folder, it's put above the folder
    const int row = indexOf(item);
    QTreeWidgetItem *placed;
    if (row > 0) {
        placed = place(item, item->parent(), row - 1);
    } else if (item->parent()) {
        placed = place(item, nullptr, mpqListWidget->indexOfTopLevelItem(item->parent()));
    } else {
        return;
    }
    selectOnly(placed);
    saveSettings();  // Save after reordering
}

void MPQSelectionPage::onMoveDownClicked()
{
    // The one selected entry, which enables the button, and needn't be the current one
    const QList<QTreeWidgetItem *> selected = mpqListWidget->selectedItems();
    if (selected.size() != 1) {
        return;
    }
    QTreeWidgetItem *item = selected.first();

    // From the bottom of a folder, it's put below the folder
    const int row = indexOf(item);
    const int count = item->parent() ? item->parent()->childCount() : mpqListWidget->topLevelItemCount();
    QTreeWidgetItem *placed;
    if (row + 1 < count) {
        placed = place(item, item->parent(), row + 2);
    } else if (item->parent()) {
        placed = place(item, nullptr, mpqListWidget->indexOfTopLevelItem(item->parent()) + 1);
    } else {
        return;
    }
    selectOnly(placed);
    saveSettings();  // Save after reordering
}

void MPQSelectionPage::onSelectionChanged()
{
    const QList<QTreeWidgetItem *> selected = mpqListWidget->selectedItems();

    // Remove button: enabled if 1 or more items selected, none of them in a folder
    bool inAFolder = false;
    for (QTreeWidgetItem *item : selected) {
        inAFolder = inAFolder || item->parent();
    }
    removeButton->setEnabled(!selected.isEmpty() && !inAFolder);

    // Move Up/Down buttons: enabled only if exactly 1 item selected
    moveUpButton  ->setEnabled(selected.size() == 1);
    moveDownButton->setEnabled(selected.size() == 1);
}

//=============================================================================
