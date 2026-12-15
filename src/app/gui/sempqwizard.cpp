/*
    SEMPQWizard - Wizard for creating Self-Executing MPQ files

    This wizard has 5 pages:
    0. Introduction
    1. SEMPQ settings (name, output, MPQ, icon), in sempqsettingspage.h
    2. Select target executable, in sempqtargetpage.h
    3. Select plugins (PluginPage, in pluginpage.h)
    4. Progress, while the SEMPQ is made, in sempqprogresspage.h
*/

#include "app/gui/sempqwizard.h"
#include "app/gui/helpers/wizardwidgets.h"
#include "app/gui/pluginpage.h"
#include "app/gui/helpers/ansitext.h"
#include "app/gui/helpers/gamedata_qt.h"
#include "sempq/SEMPQCreator.h"
#include "sempq/SEMPQParamsBuilder.h"
#include "app/gui/helpers/coremessagetext.h"
#include <QVBoxLayout>
#include <QMessageBox>
#include <QLabel>
#include <QPixmap>
#include <QFileInfo>
#include <QIcon>
#include <QScrollArea>
#include <QFrame>

//=============================================================================
// Page 0: Introduction
//=============================================================================
SEMPQIntroPage::SEMPQIntroPage(QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("Welcome to SEMPQ Creation Wizard"));
    setSubTitle(tr("Create Self-Executing MPQ (SEMPQ) files."));
    setPixmap(
            QWizard::LogoPixmap,
            QPixmap(":/icons/mpqdraft.svg").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation)
    );

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    QLabel *introLabel = new QLabel(
        tr("<p>Follow these steps to create a Self-Executing MPQ (SEMPQ) file.</p>"

        "<p><b>What are MPQs?</b><br>"
        "MPQs are archives containing game data such as graphics, sounds and other resources. "
        "They were used extensively by Blizzard Entertainment, but also Sierra OnLine's "
        "Lords of Magic.</p>"

        "<p><b>What is a SEMPQ?</b><br>"
        "A SEMPQ is a standalone executable that can contain an MPQ archive and/or plugins. "
        "When run, it automatically patches and launches a game with the embedded modifications. "
        "The user does not need to have MPQDraft installed to run a SEMPQ.</p>"

        "<p><b>Benefits of SEMPQ files:</b></p>"
        "<ul>"
        "<li>Easy distribution - share a single .exe file with others.</li>"
        "<li>No installation required - recipients just run the file.</li>"
        "<li>Automatic patching - the game is patched and launched in one step.</li>"
        "<li>Self-contained - includes all necessary MPQ data and/or plugins.</li>"
        "</ul>"

        "<p>Click <b>Next</b> to configure your SEMPQ file.</p>")
    );
    introLabel->setWordWrap(true);
    introLabel->setTextFormat(Qt::RichText);
    introLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    QScrollArea *scrollArea = new QScrollArea(this);
    scrollArea->setWidget(introLabel);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    layout->addWidget(scrollArea);
}

// Converts the UTF-8 text in the target. On failure, returns the text that couldn't be converted.
static bool convertTargetToAnsi(PatchTarget &target, QString &unsupportedText)
{
    for (std::string *text : {&target.parameters, &target.registryKey, &target.registryValue}) {
        const QString original = QString::fromStdString(*text);
        if (!toAnsiText(original, *text)) {
            unsupportedText = original;
            return false;
        }
    }

    for (std::string *path : {&target.spawnFileName, &target.targetFileName, &target.programPath}) {
        const QString original = QString::fromStdString(*path);
        if (!toAnsiPath(original, *path)) {
            unsupportedText = original;
            return false;
        }
    }
    return true;
}

// Converts the UTF-8 text in params. On failure, returns the text that couldn't be converted.
static bool convertParamsToAnsi(SEMPQCreationParams &params, QString &unsupportedText)
{
    if (!convertTargetToAnsi(params.target, unsupportedText)) {
        return false;
    }

    for (std::string *text : {&params.sempqName}) {
        const QString original = QString::fromStdString(*text);
        if (!toAnsiText(original, *text)) {
            unsupportedText = original;
            return false;
        }
    }

    for (std::string *path : {&params.mpqPath, &params.iconPath, &params.outputPath}) {
        const QString original = QString::fromStdString(*path);
        if (!toAnsiPath(original, *path)) {
            unsupportedText = original;
            return false;
        }
    }

    return true;
}

bool SEMPQWizard::buildCreationParams(SEMPQCreationParams &params, QString &errorMessage)
{
    // Extract basic settings from wizard pages
    SEMPQBasicSettings basicSettings;
    basicSettings.sempqName  = settingsPage->getSEMPQName() .toStdString();
    basicSettings.mpqPath    = settingsPage->getMPQPath()   .toStdString();
    basicSettings.iconPath   = settingsPage->getIconPath()  .toStdString();
    basicSettings.outputPath = settingsPage->getOutputPath().toStdString();

    // Extract target settings from wizard pages
    SEMPQTargetSettings targetSettings = targetPage->getTargetSettings();

    // Get plugin modules with full metadata (component IDs, module IDs, etc.)
    std::vector<MPQDRAFTPLUGINMODULE> pluginModules;
    if (!pluginPage->getSelectedPluginModules(pluginModules, errorMessage)) {
        return false;
    }

    // Build SEMPQ creation parameters
    CoreMessage builderError;
    if (!buildSEMPQParams(basicSettings, targetSettings, pluginModules, params, builderError)) {
        errorMessage = coreMessageText(builderError);
        return false;
    }

    // The wizard's text is UTF-8 up to here, and the SEMPQ creator and stub need it in ANSI
    QString unsupportedText;
    if (!convertParamsToAnsi(params, unsupportedText)) {
        errorMessage = unsupportedTextMessage(unsupportedText);
        return false;
    }

    return true;
}

bool SEMPQWizard::validateCurrentPage()
{
    if (!QWizard::validateCurrentPage()) {
        return false;
    }
    if (currentPage() != pluginPage) {
        return true;
    }

    SEMPQCreationParams params;
    QString errorMessage;
    CoreMessage problem;
    if (buildCreationParams(params, errorMessage) && checkSEMPQParams(params, problem)) {
        return true;
    }
    QMessageBox::critical(this, tr("The SEMPQ Can't Be Made"), errorMessage.isEmpty() ? coreMessageText(problem) : errorMessage);
    return false;
}

//=============================================================================
// Main Wizard
//=============================================================================
SEMPQWizard::SEMPQWizard(QWidget *parent)
    : QWizard(parent)
{
    setWindowTitle(tr("MPQDraft SEMPQ Wizard"));
    setWizardStyle(QWizard::ModernStyle);
    setOption(QWizard::HaveHelpButton, false);

    // Enable the minimize and maximize buttons - use the Window flag instead of Dialog
    setWindowFlags(Qt::Window | Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);

    // Set window icon (needed after setWindowFlags resets it)
    setWindowIcon(QIcon(":/icons/mpqdraft.ico"));

    // The sidebar image, framed
    setPixmap(QWizard::WatermarkPixmap, framedSidebarPixmap(QPixmap(":/images/wizard.png"), 25));

    // Create pages
    introPage    = new SEMPQIntroPage(this);
    settingsPage = new SEMPQSettingsPage(this);
    targetPage   = new SEMPQTargetPage(this);
    pluginPage   = new PluginPage(PluginPage::Mode::SEMPQ, this);
    progressPage = new SEMPQProgressPage(this);

    // Add pages
    addPage(introPage);
    addPage(settingsPage);
    addPage(targetPage);
    addPage(pluginPage);
    addPage(progressPage);

    // What the progress page shows, and makes the SEMPQ from
    progressPage->setSummary([this]() {
        SEMPQSummary summary;
        for (const std::string &plugin : pluginPage->getSelectedPluginPaths()) {
            summary.pluginNames << QFileInfo(fromAnsi(plugin)).fileName();
        }
        summary.hasMPQ = !settingsPage->getMPQPath().trimmed().isEmpty();
        summary.iconPath = settingsPage->getIconPath();
        summary.outputPath = settingsPage->getOutputPath();
        return summary;
    });
    progressPage->setParamsBuilder([this](SEMPQCreationParams &params, QString &errorMessage) {
        return buildCreationParams(params, errorMessage);
    });

    // A SEMPQ without an MPQ needs a plugin to do anything
    pluginPage->setPluginRequired([this]() { return settingsPage->getMPQPath().trimmed().isEmpty(); });

    // The plugins are told what they'll be used with before the SEMPQ is written.
    // Its players' copies of the game may differ from the one installed here.
    pluginPage->setReadinessInput([this]() {
        PluginManager::ReadinessInput input;
        input.forSEMPQ = true;
        std::string mpq;
        if (!settingsPage->getMPQPath().trimmed().isEmpty() && toAnsiPath(settingsPage->getMPQPath().trimmed(), mpq)) {
            input.mpqs.push_back(mpq);
        }

        // The target as the SEMPQ will have it. One that can't be made can't be told of either.
        PatchTarget target;
        CoreMessage unused;
        QString unsupportedText;
        if (buildSEMPQTarget(targetPage->getTargetSettings(), target, unused) && convertTargetToAnsi(target, unsupportedText)) {
            input.setTarget(target);
        }
        return input;
    });

    // Wide rather than tall, and as tall as the patch wizard opens
    setMinimumSize(900, 540);
}

void SEMPQWizard::accept()
{
    // The progress page will handle the actual creation.
    // Just call the base class accept() which will close the wizard.
    QWizard::accept();
}

void SEMPQWizard::reject()
{
    // Make sure the progress page cleans up its worker thread.
    // The cleanupPage() method will be called automatically.
    QWizard::reject();
}
