#include "app/gui/sempqprogresspage.h"
#include "app/gui/helpers/ansitext.h"
#include "sempq/SEMPQCreator.h"
#include "app/gui/helpers/coremessagetext.h"
#include <QAbstractButton>
#include <QVBoxLayout>
#include <QMessageBox>
#include <QLabel>
#include <QPixmap>
#include <QFileInfo>
#include <QTimer>


SEMPQProgressPage::SEMPQProgressPage(QWidget *parent)
    : QWizardPage(parent)
    , creationComplete(false)
    , worker(nullptr)
    , hasMPQ(true)
{
    setTitle(tr("Creating SEMPQ"));
    setSubTitle(tr("Please wait while your SEMPQ file is being created..."));

    // Without a Back button, as the page can't be gone back from
    setFinalPage(true);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setSpacing(20);

    statusLabel = new QLabel("", this);
    statusLabel->setObjectName("statusLabel");
    statusLabel->setWordWrap(true);
    QFont statusFont = statusLabel->font();
    statusFont.setPointSize(10);
    statusLabel->setFont(statusFont);
    layout->addWidget(statusLabel);

    progressBar = new QProgressBar(this);
    progressBar->setRange(0, 100);
    progressBar->setValue(0);
    progressBar->setTextVisible(false);
    layout->addWidget(progressBar);

    percentLabel = new QLabel("0%", this);
    percentLabel->setAlignment(Qt::AlignCenter);
    QFont percentFont = percentLabel->font();
    percentFont.setPointSize(12);
    percentFont.setBold(true);
    percentLabel->setFont(percentFont);
    layout->addWidget(percentLabel);

    progressLog = new QTextEdit(this);
    progressLog->setObjectName("progressLog");
    progressLog->setReadOnly(true);
    progressLog->setMinimumHeight(200);
    progressLog->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    layout->addWidget(progressLog, 1);
}

SEMPQProgressPage::~SEMPQProgressPage()
{
    if (worker) {
        worker->requestCancellation();
        worker->wait();
        delete worker;
        worker = nullptr;
    }
}

void SEMPQProgressPage::cleanupPage()
{
    // The user went back or cancelled
    if (worker) {
        worker->requestCancellation();
        worker->wait();
        delete worker;
        worker = nullptr;
    }

    QWizardPage::cleanupPage();
}

void SEMPQProgressPage::initializePage()
{
    creationComplete = false;
    hasMPQ = true;

    progressBar ->setValue(0);
    percentLabel->setText("0%");
    statusLabel ->setText(tr("Initializing..."));
    progressLog ->clear();
    lastLoggedProgress = -1;
    pluginNames.clear();

    const SEMPQSummary shown = summary ? summary() : SEMPQSummary();
    pluginNames = shown.pluginNames;
    hasMPQ = shown.hasMPQ;

    // With no step started
    rebuildProgressLog(0);

    // The SEMPQ's icon as the page's logo, or StarDraft's if it has none or it can't be read
    QPixmap iconPixmap;
    if (!shown.iconPath.isEmpty() && QFileInfo::exists(shown.iconPath)) {
        iconPixmap = QPixmap(shown.iconPath);
    }
    if (iconPixmap.isNull()) {
        iconPixmap = QPixmap(":/icons/StarDraft.png");
    }
    if (!iconPixmap.isNull()) {
        setPixmap(QWizard::LogoPixmap, iconPixmap.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }

    statusLabel->setText(tr("Writing to file: %1").arg(shown.outputPath));

    // Once the page is shown
    QTimer::singleShot(100, this, &SEMPQProgressPage::startCreation);
}

bool SEMPQProgressPage::isComplete() const
{
    return creationComplete;
}

void SEMPQProgressPage::startCreation()
{
    if (worker) {
        worker->requestCancellation();
        worker->wait();
        delete worker;
        worker = nullptr;
    }

    // Everything is read from the pages, and asked of the plugins, here on the
    // wizard's thread. The worker thread only writes the file.
    SEMPQCreationParams params;
    QString errorMessage;
    if (!buildParams || !buildParams(params, errorMessage)) {
        onCreationComplete(false, errorMessage);
        return;
    }

    worker = new SEMPQCreationWorker(params, this);

    connect(worker, &SEMPQCreationWorker::progressUpdate,   this, &SEMPQProgressPage::onProgressUpdate);
    connect(worker, &SEMPQCreationWorker::creationComplete, this, &SEMPQProgressPage::onCreationComplete);

    // Cancel needs nothing of its own here: QWizard's reject() runs cleanupPage, which stops the worker

    worker->start();
}

void SEMPQProgressPage::rebuildProgressLog(int progress)
{
    QString html;
    QString doneIcon    = "[X]";
    QString activeIcon  = "[>]";
    QString pendingIcon = "[ ]";

    if (progress >= SEMPQCreator::WRITE_PLUGINS_INITIAL_PROGRESS) {
        html += QString("<span style='font-weight: bold; color: green;'>%1 %2</span><br>").arg(doneIcon, tr("Writing Executable Code"));
    } else if (progress >= SEMPQCreator::WRITE_STUB_INITIAL_PROGRESS) {
        html += QString("<span style='font-style: italic; color: blue;'>%1 %2</span><br>").arg(activeIcon, tr("Writing Executable Code"));
    } else {
        html += QString("<span style='color: gray;'>%1 %2</span><br>").arg(pendingIcon, tr("Writing Executable Code"));
    }

    int pluginCount = pluginNames.size();
    QString pluginStepLabel = tr("Writing %1 Plugin(s)", "", pluginCount).arg(pluginCount);

    if (progress >= SEMPQCreator::WRITE_MPQ_INITIAL_PROGRESS) {
        html += QString("<span style='font-weight: bold; color: green;'>%1 %2</span><br>").arg(doneIcon, pluginStepLabel);
    } else if (progress >= SEMPQCreator::WRITE_PLUGINS_INITIAL_PROGRESS) {
        html += QString("<span style='font-style: italic; color: blue;'>%1 %2</span><br>").arg(activeIcon, pluginStepLabel);
    } else {
        html += QString("<span style='color: gray;'>%1 %2</span><br>").arg(pendingIcon, pluginStepLabel);
    }

    for (int i = 0; i < pluginNames.size(); i++) {
        QString pluginName = pluginNames[i];

        // The plugins share the progress between them evenly
        double pluginProgressRange = (double)SEMPQCreator::WRITE_PLUGINS_PROGRESS_SIZE / pluginNames.size();
        double pluginStartProgress = SEMPQCreator::WRITE_PLUGINS_INITIAL_PROGRESS + (i * pluginProgressRange);
        double pluginEndProgress   = pluginStartProgress + pluginProgressRange;

        if (progress >= pluginEndProgress) {
            html += QString("  <span style='font-weight: bold; color: green;'>%1 %2</span><br>")
                .arg(doneIcon, tr("Writing plugin %1").arg(pluginName.toHtmlEscaped()));
        } else if (progress >= pluginStartProgress && progress < pluginEndProgress) {
            html += QString("  <span style='font-style: italic; color: blue;'>%1 %2</span><br>")
                .arg(activeIcon, tr("Writing plugin %1").arg(pluginName.toHtmlEscaped()));
        } else {
            html += QString("  <span style='color: gray;'>%1 %2</span><br>")
                .arg(pendingIcon, tr("Writing plugin %1").arg(pluginName.toHtmlEscaped()));
        }
    }

    if (hasMPQ) {
        if (progress >= SEMPQCreator::WRITE_FINISHED) {
            html += QString("<span style='font-weight: bold; color: green;'>%1 %2</span><br>").arg(doneIcon, tr("Writing MPQ Data"));
        } else if (progress >= SEMPQCreator::WRITE_MPQ_INITIAL_PROGRESS) {
            html += QString("<span style='font-style: italic; color: blue;'>%1 %2</span><br>").arg(activeIcon, tr("Writing MPQ Data"));
        } else {
            html += QString("<span style='color: gray;'>%1 %2</span><br>").arg(pendingIcon, tr("Writing MPQ Data"));
        }
    } else {
        if (progress >= SEMPQCreator::WRITE_MPQ_INITIAL_PROGRESS) {
            html += QString("<span style='font-weight: bold; color: gray;'>%1 %2</span><br>").arg(doneIcon, tr("No MPQ Data (plugins only)"));
        } else {
            html += QString("<span style='color: gray;'>%1 %2</span><br>").arg(pendingIcon, tr("No MPQ Data (plugins only)"));
        }
    }

    progressLog->setHtml(html);
}

void SEMPQProgressPage::onProgressUpdate(int progress, const QString& /*statusText*/)
{
    progressBar ->setValue(progress);
    percentLabel->setText(QString("%1%").arg(progress));

    wizard()->setWindowTitle(tr("MPQDraft SEMPQ Wizard [%1%]").arg(progress));

    // The log only shows which steps are done, so it's redrawn only when that can have changed
    if (progress != lastLoggedProgress) {
        lastLoggedProgress = progress;
        rebuildProgressLog(progress);
    }
}

void SEMPQProgressPage::onCreationComplete(bool success, const QString& message)
{
    creationComplete = true;

    // Without the percentage
    wizard()->setWindowTitle(tr("MPQDraft SEMPQ Wizard"));

    if (worker) {
        worker->wait();
        delete worker;
        worker = nullptr;
    }

    if (success) {
        percentLabel->setText("100%");
        progressBar ->setValue(SEMPQCreator::WRITE_FINISHED);

        QString html = progressLog->toHtml();
        html += QString("<span style='font-weight: bold; color: green;'>[X] %1</span>").arg(tr("Finished - SEMPQ created successfully"));
        progressLog->setHtml(html);

        QList<QWizard::WizardButton> layout;
        layout << QWizard::Stretch << QWizard::FinishButton;
        wizard()->setButtonLayout(layout);

        wizard()->button(QWizard::FinishButton)->setEnabled(true);

        wizard()->button(QWizard::FinishButton)->setFocus();

    } else {
        QString html = progressLog->toHtml();
        html += QString("<span style='font-weight: bold; color: red;'>[X] %1</span>").arg(tr("Failed to create SEMPQ!"));
        progressLog->setHtml(html);

        QMessageBox::critical(this, tr("Error"), message);

        QList<QWizard::WizardButton> layout;
        layout << QWizard::Stretch << QWizard::FinishButton;
        wizard()->setButtonLayout(layout);

        wizard()->button(QWizard::FinishButton)->setEnabled(true);

        wizard()->button(QWizard::FinishButton)->setFocus();
    }

    emit completeChanged();
}

SEMPQCreationWorker::SEMPQCreationWorker(const SEMPQCreationParams &params, QObject *parent)
    : QThread(parent)
    , params(params)
    , cancelRequested(false)
{
}

void SEMPQCreationWorker::requestCancellation()
{
    cancelRequested = true;
}

void SEMPQCreationWorker::run()
{
    auto progressCallback = [this](int progress, const std::string& statusText) {
        emit progressUpdate(progress, fromAnsi(statusText));
    };

    auto cancellationCheck = [this]() -> bool {
        return cancelRequested.load();
    };

    CoreMessage errorMessage;
    const bool success = creator.createSEMPQ(params, progressCallback, cancellationCheck, errorMessage);

    if (success) {
        emit creationComplete(true, tr("SEMPQ file '%1' created successfully!").arg(fromAnsi(params.outputPath)));
    } else {
        emit creationComplete(false, coreMessageText(errorMessage));
    }
}
