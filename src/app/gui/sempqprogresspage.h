/*
    SEMPQProgressPage - The SEMPQ wizard's last page, which makes the SEMPQ on a thread of its own
*/

#ifndef SEMPQPROGRESSPAGE_H
#define SEMPQPROGRESSPAGE_H

#include <QWizardPage>
#include <QLabel>
#include <QProgressBar>
#include <QTextEdit>
#include <QThread>
#include <atomic>

#include "core/MPQDraftPlugin.h"  // SEMPQCreator.h only declares the plugins' modules
#include "sempq/SEMPQCreator.h"
#include "app/EmbeddedBinaries.h"
#include <functional>

class SEMPQCreationWorker;

//=============================================================================
// Page 4: Progress Page
//=============================================================================
// What the progress page shows of the SEMPQ it makes
struct SEMPQSummary {
    QStringList pluginNames;  // The ticked plugins' file names, in the order they're written
    bool hasMPQ = true;       // Whether an MPQ is written, or only plugins
    QString iconPath;         // The SEMPQ's icon, or empty for MPQDraft's
    QString outputPath;
};

class SEMPQProgressPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit SEMPQProgressPage(QWidget *parent = nullptr);
    ~SEMPQProgressPage();

    void initializePage() override;
    bool isComplete() const override;
    void cleanupPage() override;

    void startCreation();

    // Set by the wizard: what's shown of the SEMPQ, as the page is shown
    void setSummary(std::function<SEMPQSummary()> provider) { summary = provider; }
    // Set by the wizard: what the SEMPQ is made from, built on the wizard's
    // thread as SEMPQWizard::buildCreationParams builds it
    void setParamsBuilder(std::function<bool(SEMPQCreationParams &, QString &)> builder) { buildParams = builder; }

private slots:
    void onProgressUpdate(int progress, const QString& statusText);
    void onCreationComplete(bool success, const QString& message);

private:
    QLabel *statusLabel;
    QProgressBar *progressBar;
    QLabel *percentLabel;
    QTextEdit *progressLog;

    bool creationComplete;

    SEMPQCreationWorker *worker;

    // Progress tracking
    std::function<SEMPQSummary()> summary;
    std::function<bool(SEMPQCreationParams &, QString &)> buildParams;
    QStringList pluginNames;
    bool hasMPQ;  // Whether an MPQ file was specified
    int lastLoggedProgress = -1;  // The progress the log was last drawn for

    void rebuildProgressLog(int progress);
};

// Worker thread for SEMPQ creation. It's given everything the SEMPQ is made
// from when it's created, on the wizard's thread, and touches neither the
// wizard's pages nor the plugins, which belong to that thread.
class SEMPQCreationWorker : public QThread
{
    Q_OBJECT

public:
    // The text in params is in the system code page, as the SEMPQ creator takes it
    explicit SEMPQCreationWorker(const SEMPQCreationParams &params, QObject *parent = nullptr);

    // Can be called from any thread
    void requestCancellation();

signals:
    void progressUpdate(int progress, const QString& statusText);
    void creationComplete(bool success, const QString& message);

protected:
    void run() override;

private:
    const SEMPQCreationParams params;
    SEMPQCreator creator{embeddedSEMPQBinaries()};
    std::atomic<bool> cancelRequested;
};

#endif // SEMPQPROGRESSPAGE_H
