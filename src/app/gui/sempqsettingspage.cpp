/*
    SEMPQSettingsPage - The SEMPQ wizard's settings: its name, output, MPQ and icon
*/

#include "app/gui/sempqsettingspage.h"
#include "app/gui/helpers/appsettings.h"
#include "app/gui/helpers/wizardwidgets.h"
#include "app/gui/helpers/ansilengthvalidator.h"
#include "app/gui/helpers/writablefolder.h"
#include "app/gui/helpers/ansitext.h"
#include "core/LaunchPaths.h"
#include "app/gui/helpers/gamedata_qt.h"
#include "sempq/IconFile.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QLabel>
#include <QPixmap>
#include <QFileInfo>
#include <QIcon>
#include <QRegularExpression>
#include <QDir>


//=============================================================================
// Page 1: SEMPQ Settings
//=============================================================================
SEMPQSettingsPage::SEMPQSettingsPage(QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("SEMPQ Settings"));
    setSubTitle(tr("Configure the self-executing MPQ file to create."));
    setPixmap(
            QWizard::LogoPixmap,
            QPixmap(":/icons/mpq.svg").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation)
    );

    QVBoxLayout *layout = new QVBoxLayout(this);

    // SEMPQ name. The SEMPQ holds 31 bytes of it in ANSI, which is fewer
    // characters in Chinese, Japanese or Korean.
    QLabel *nameLabel = new QLabel(tr("SEMPQ Name:"), this);
    layout->addWidget(nameLabel);
    sempqNameEdit = new QLineEdit(this);
    sempqNameEdit->setObjectName("sempqNameEdit");
    sempqNameEdit->setPlaceholderText(tr("e.g., My Mod"));
    sempqNameEdit->setValidator(new AnsiLengthValidator(31, 0, sempqNameEdit));
    layout->addWidget(sempqNameEdit);

    layout->addSpacing(20);

    // Source MPQ with icon to the left of both label and input
    QHBoxLayout *mpqSectionLayout = new QHBoxLayout();

    // MPQ icon on the left
    mpqIconLabel = new QLabel(this);
    QPixmap mpqPixmap(":/icons/mpq.svg");
    mpqIconLabel->setPixmap(mpqPixmap.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    mpqIconLabel->setFixedSize(64, 64);
    mpqIconLabel->setAlignment(Qt::AlignTop);
    mpqSectionLayout->addWidget(mpqIconLabel);

    // Vertical layout for label and input
    QVBoxLayout *mpqVerticalLayout = new QVBoxLayout();
    QLabel *mpqLabel = new QLabel(tr("MPQ File to package:"), this);
    mpqVerticalLayout->addWidget(mpqLabel);

    QHBoxLayout *mpqInputLayout = new QHBoxLayout();
    mpqPathEdit = new QLineEdit(this);
    mpqPathEdit->setPlaceholderText(tr("Optional - leave empty for plugins-only SEMPQ"));
    browseMPQButton = new QPushButton(tr("Open &MPQ..."), this);
    connect(browseMPQButton, &QPushButton::clicked, this, &SEMPQSettingsPage::onBrowseMPQClicked);
    connect(mpqPathEdit, &QLineEdit::textChanged, this, &SEMPQSettingsPage::onMPQPathChanged);
    mpqInputLayout->addWidget(mpqPathEdit);
    mpqInputLayout->addWidget(browseMPQButton);
    mpqVerticalLayout->addLayout(mpqInputLayout);

    mpqSectionLayout->addLayout(mpqVerticalLayout);
    layout->addLayout(mpqSectionLayout);

    layout->addSpacing(20);

    // Output path with save icon to the left of both label and input
    QHBoxLayout *outputSectionLayout = new QHBoxLayout();

    // Save icon on the left
    outputIconLabel = new QLabel(this);
    QPixmap savePixmap(":/icons/save.svg");
    outputIconLabel->setPixmap(savePixmap.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    outputIconLabel->setFixedSize(64, 64);
    outputIconLabel->setAlignment(Qt::AlignTop);
    outputSectionLayout->addWidget(outputIconLabel);

    // Vertical layout for label and input
    QVBoxLayout *outputVerticalLayout = new QVBoxLayout();
    QLabel *outputLabel = new QLabel(tr("Output Path:"), this);
    outputVerticalLayout->addWidget(outputLabel);

    QHBoxLayout *outputInputLayout = new QHBoxLayout();
    outputPathEdit = new QLineEdit(this);
    outputPathEdit->setObjectName("outputPathEdit");
    outputPathEdit->setPlaceholderText(tr("Where to save the SEMPQ file"));
    browseOutputButton = new QPushButton(tr("&Save SEMPQ..."), this);
    connect(browseOutputButton, &QPushButton::clicked, this, &SEMPQSettingsPage::onBrowseOutputClicked);
    connect(outputPathEdit, &QLineEdit::textChanged, this, &SEMPQSettingsPage::onOutputPathChanged);
    outputInputLayout->addWidget(outputPathEdit);
    outputInputLayout->addWidget(browseOutputButton);
    outputVerticalLayout->addLayout(outputInputLayout);

    outputSectionLayout->addLayout(outputVerticalLayout);
    layout->addLayout(outputSectionLayout);

    layout->addSpacing(20);

    // Icon with preview to the left of both label and input
    QHBoxLayout *iconSectionLayout = new QHBoxLayout();

    // Icon preview on the left
    iconPreviewLabel = new QLabel(this);
    iconPreviewLabel->setFixedSize(64, 64);
    iconPreviewLabel->setAlignment(Qt::AlignTop);
    iconSectionLayout->addWidget(iconPreviewLabel);

    // Vertical layout for label and input
    QVBoxLayout *iconVerticalLayout = new QVBoxLayout();
    QLabel *iconLabel = new QLabel(tr("Icon of SEMPQ (optional):"), this);
    iconVerticalLayout->addWidget(iconLabel);

    QHBoxLayout *iconInputLayout = new QHBoxLayout();
    iconPathEdit = new QLineEdit(this);
    iconPathEdit->setObjectName("iconPathEdit");
    iconPathEdit->setPlaceholderText(tr("Select an icon file (.ico)"));
    browseIconButton = new QPushButton(tr("Browse for &Icon..."), this);
    connect(browseIconButton, &QPushButton::clicked, this, &SEMPQSettingsPage::onBrowseIconClicked);
    connect(iconPathEdit, &QLineEdit::textChanged, this, &SEMPQSettingsPage::onIconPathChanged);
    iconInputLayout->addWidget(iconPathEdit);
    iconInputLayout->addWidget(browseIconButton);
    iconVerticalLayout->addLayout(iconInputLayout);

    iconSectionLayout->addLayout(iconVerticalLayout);
    layout->addLayout(iconSectionLayout);

    // Make all browse buttons the same width
    int maxWidth = qMax(browseMPQButton   ->sizeHint().width(),
                   qMax(browseOutputButton->sizeHint().width(),
                        browseIconButton  ->sizeHint().width()));
    browseMPQButton   ->setFixedWidth(maxWidth);
    browseOutputButton->setFixedWidth(maxWidth);
    browseIconButton  ->setFixedWidth(maxWidth);

    layout->addStretch();

    // Connect text changes to completeChanged signal for validation
    connect(sempqNameEdit,  &QLineEdit::textChanged, this, &SEMPQSettingsPage::completeChanged);
    connect(mpqPathEdit,    &QLineEdit::textChanged, this, &SEMPQSettingsPage::completeChanged);
    connect(outputPathEdit, &QLineEdit::textChanged, this, &SEMPQSettingsPage::completeChanged);
    connect(iconPathEdit,   &QLineEdit::textChanged, this, &SEMPQSettingsPage::completeChanged);

    // Connect field changes to save settings
    connect(sempqNameEdit,  &QLineEdit::textChanged, this, &SEMPQSettingsPage::saveSettings);
    connect(mpqPathEdit,    &QLineEdit::textChanged, this, &SEMPQSettingsPage::saveSettings);
    connect(iconPathEdit,   &QLineEdit::textChanged, this, &SEMPQSettingsPage::saveSettings);
    connect(outputPathEdit, &QLineEdit::textChanged, this, &SEMPQSettingsPage::saveSettings);

    SEMPQSettingsPage::onIconPathChanged();
}

bool SEMPQSettingsPage::isComplete() const
{
    // Page is complete if all required fields are non-empty AND valid
    // Note: MPQ path is optional - SEMPQs can be created with only plugins
    return !sempqNameEdit ->text().trimmed().isEmpty() &&
           !outputPathEdit->text().trimmed().isEmpty() &&
           isMPQPathValid() &&
           isIconPathValid() &&
           isOutputPathValid();
}

bool SEMPQSettingsPage::validatePage()
{
    QString outputPath = outputPathEdit->text().trimmed();
    QFileInfo outputFileInfo(outputPath);

    if (!canCreateFilesIn(outputFileInfo.absolutePath())) {
        QMessageBox::warning(this, tr("Error"), tr("No write permission to directory"));
        return false;
    }

    // Check if the output file already exists and prompt for overwriting

    if (outputFileInfo.exists()) {
        QMessageBox msgBox(this);
        msgBox.setIcon(QMessageBox::Warning);
        msgBox.setWindowTitle(tr("File Already Exists"));
        msgBox.setText(QString(tr("The file '%1' already exists.")).arg(outputPath));
        msgBox.setInformativeText(tr("Do you want to overwrite it?"));
        msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        msgBox.setDefaultButton(QMessageBox::No);

        int result = msgBox.exec();

        if (result == QMessageBox::No) {
            // User chose not to overwrite - stay on this page
            return false;
        }
    }

    // Allow proceeding to next page
    return true;
}

void SEMPQSettingsPage::initializePage()
{
    loadSettings();
    QWizardPage::initializePage();
}

void SEMPQSettingsPage::cleanupPage()
{
    QWizardPage::cleanupPage();
}

void SEMPQSettingsPage::saveSettings()
{
    AppSettings::SEMPQSettingsPage page;
    page.sempqName = sempqNameEdit->text();
    page.mpqPath = mpqPathEdit->text();
    page.iconPath = iconPathEdit->text();
    page.outputPath = outputPathEdit->text();
    AppSettings::setSEMPQSettingsPage(page);
}

void SEMPQSettingsPage::loadSettings()
{
    const AppSettings::SEMPQSettingsPage page = AppSettings::sempqSettingsPage();

    {
        // Block signals while loading to avoid triggering saves
        const QSignalBlocker blockName(sempqNameEdit), blockMPQ(mpqPathEdit), blockIcon(iconPathEdit), blockOutput(outputPathEdit);
        sempqNameEdit ->setText(page.sempqName);
        mpqPathEdit   ->setText(page.mpqPath);
        iconPathEdit  ->setText(page.iconPath);
        outputPathEdit->setText(page.outputPath);
    }

    // Trigger validation and icon preview update
    onMPQPathChanged();
    onIconPathChanged();
    onOutputPathChanged();
}

QString SEMPQSettingsPage::getSEMPQName() const
{
    return sempqNameEdit->text();
}

QString SEMPQSettingsPage::getMPQPath() const
{
    return mpqPathEdit->text();
}

QString SEMPQSettingsPage::getIconPath() const
{
    return iconPathEdit->text();
}

QString SEMPQSettingsPage::getOutputPath() const
{
    return outputPathEdit->text();
}

void SEMPQSettingsPage::validateMPQPath()
{
    QString mpqPath = mpqPathEdit->text().trimmed();

    markField(mpqPathEdit, mpqPath.isEmpty() ? QString() : fileProblem(mpqPath));
}

void SEMPQSettingsPage::onMPQPathChanged()
{
    validateMPQPath();
}

void SEMPQSettingsPage::onBrowseMPQClicked()
{
    QString startDir = AppSettings::lastFolder(AppSettings::Folder::SEMPQMPQ);

    QString fileName = QFileDialog::getOpenFileName(
        this,
        tr("Select MPQ File"),
        startDir,
        tr("MPQ Archives (*.mpq *.d2m);;All Files (*.*)")
    );

    if (!fileName.isEmpty()) {
        mpqPathEdit->setText(fileName);
        AppSettings::setLastFolderOf(AppSettings::Folder::SEMPQMPQ, fileName);
        outputPathEdit->setFocus();
    }
}

void SEMPQSettingsPage::onBrowseOutputClicked()
{
    QString startDir = AppSettings::lastFolder(AppSettings::Folder::SEMPQOutput);

    QString fileName = QFileDialog::getSaveFileName(
        this,
        tr("Save SEMPQ File As"),
        startDir,
        tr("Executable Files (*.exe);;All Files (*.*)")
    );

    if (!fileName.isEmpty()) {
        outputPathEdit->setText(fileName);
        AppSettings::setLastFolderOf(AppSettings::Folder::SEMPQOutput, fileName);
        iconPathEdit->setFocus();
    }
}

void SEMPQSettingsPage::onBrowseIconClicked()
{
    QString startDir = AppSettings::lastFolder(AppSettings::Folder::SEMPQIcon);

    QString fileName = QFileDialog::getOpenFileName(
            this,
            tr("Select Icon File"),
            startDir,
            tr("Icon Files (*.ico);;All Files (*.*)")
    );

    if (!fileName.isEmpty()) {
        iconPathEdit->setText(fileName);
        AppSettings::setLastFolderOf(AppSettings::Folder::SEMPQIcon, fileName);
        iconPathEdit->selectAll();
        iconPathEdit->setFocus();
    }
}

void SEMPQSettingsPage::onIconPathChanged()
{
    updateIconPreview();
    validateIconPath();
}

void SEMPQSettingsPage::onOutputPathChanged()
{
    validateOutputPath();
}

void SEMPQSettingsPage::validateIconPath()
{
    QString errorMessage;
    markField(iconPathEdit, isIconPathValid(&errorMessage) ? QString() : errorMessage);
}

bool SEMPQSettingsPage::isIconPathValid(QString *errorMessage) const
{
    QString iconPath = iconPathEdit->text().trimmed();

    // The icon is optional
    if (iconPath.isEmpty()) {
        return true;
    }

    QFileInfo fileInfo(iconPath);
    if (!fileInfo.exists()) {
        if (errorMessage) *errorMessage = tr("File does not exist");
        return false;
    }
    if (!fileInfo.isFile()) {
        if (errorMessage) *errorMessage = tr("Path is not a file");
        return false;
    }

    // The SEMPQ creator's own check, which only takes .ico files. Qt would load a .png too.
    std::string ansiPath, reason;
    if (!toAnsiPath(QDir::toNativeSeparators(iconPath), ansiPath) || !validateIconFile(ansiPath, reason)) {
        if (errorMessage) *errorMessage = tr("File is not a valid icon");
        return false;
    }
    return true;
}

bool SEMPQSettingsPage::isMPQPathValid() const
{
    QString mpqPath = mpqPathEdit->text().trimmed();

    // Empty MPQ path is valid - SEMPQs can be created with only plugins
    if (mpqPath.isEmpty()) {
        return true;
    }

    // If a path is specified, it must exist and be a file
    QFileInfo fileInfo(mpqPath);
    if (!fileInfo.exists() || !fileInfo.isFile()) {
        return false;
    }

    return true;
}

void SEMPQSettingsPage::validateOutputPath()
{
    QString outputPath = outputPathEdit->text().trimmed();

    QString errorMessage;
    if (outputPath.isEmpty() || !isOutputPathValid(&errorMessage)) {
        markField(outputPathEdit, errorMessage);
        return;
    }

    // If the file exists, show a warning style (yellow) but don't mark as invalid
    QFileInfo fileInfo(outputPath);
    if (fileInfo.exists()) {
        outputPathEdit->setStyleSheet("QLineEdit { border: 2px solid #ffa500; background-color: #fff4e0; }");
        outputPathEdit->setToolTip(tr("Warning: File already exists and will be overwritten"));
    } else {
        markField(outputPathEdit, QString());
    }
}

bool SEMPQSettingsPage::isOutputPathValid(QString *errorMessage) const
{
    QString outputPath = outputPathEdit->text().trimmed();

    if (outputPath.isEmpty()) {
        if (errorMessage) *errorMessage = tr("Output path is empty");
        return false;
    }

    // Check for illegal characters in the path
    // Windows: < > " | ? * and control characters (0-31)
    QRegularExpression illegalChars;
    illegalChars.setPattern("[<>\"|?*\\x00-\\x1F]");

    QRegularExpressionMatch match = illegalChars.match(outputPath);
    if (match.hasMatch()) {
        if (errorMessage) *errorMessage = tr("Path contains illegal character: '%1'").arg(match.captured(0));
        return false;
    }

    // A SEMPQ is a program, and Windows only runs it as one if its name says so
    if (!hasExeExtension(outputPath.toStdString(), CODE_PAGE_UTF8)) {
        if (errorMessage) *errorMessage = tr("The file name has to end in .exe");
        return false;
    }

    // Check if the directory exists (not the file itself, just the parent directory)
    QFileInfo fileInfo(outputPath);
    QDir parentDir = fileInfo.absoluteDir();

    if (!parentDir.exists()) {
        if (errorMessage) *errorMessage = tr("Directory does not exist");
        return false;
    }

    // Whether files can be made in the directory is tried in validatePage, so
    // that no file is made while the path is typed

    // File existence is just a warning, not an error
    return true;
}

void SEMPQSettingsPage::updateIconPreview()
{
    QString iconPath = iconPathEdit->text().trimmed();

    // Try to load custom icon, fall back to default StarDraft icon
    QPixmap pixmap(iconPath);
    if (pixmap.isNull()) {
        pixmap.load(":/icons/StarDraft.png");
    }
    iconPreviewLabel->setPixmap(pixmap.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
