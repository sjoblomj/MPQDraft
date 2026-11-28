/*
    MPQDraft Qt GUI - GUI Entry Point

    This is the Qt-based GUI for MPQDraft, replacing the old MFC GUI.
    It provides a modern, cross-platform interface while maintaining
    compatibility with the existing plugin system.
*/

#include "app/gui/main_gui.h"
#include <QApplication>
#include <QMessageBox>
#include <QIcon>
#include <QTimer>
#include "app/gui/mainwindow.h"
#include "app/gui/helpers/highdpi.h"
#include "version.h"
#ifdef _WIN32
#include "common/QDebug.h"

// What the GUI writes with qDebug and the like goes to the debug log too, when it's on
static void writeToDebugLog(QtMsgType, const QMessageLogContext &, const QString &message)
{
    QDebugWriteEntry("%s", message.toLocal8Bit().constData());
}
#endif

// Core Qt GUI initialization - used by both standalone and integrated builds
// argvInUtf8 is whether argv is in UTF-8, as MPQDraft.cpp's WinMain makes it,
// rather than as the C runtime gives it to main
static int runQtGuiCore(int argc, char *argv[], bool argvInUtf8)
{
#ifdef _WIN32
    // The debug log, turned on with MPQDRAFT_DEBUG_LOG, which the games started get too
    if (QDebugOpenLogFile("MPQDraft", NULL, 0)) {
        qInstallMessageHandler(writeToDebugLog);
        QDebugWriteEntry("MPQDraft, version %s", MPQDRAFT_VERSION);
    }
    struct LogCloser
    {
        ~LogCloser() { QDebugCloseLogFile(); }
    } closeLog;
#endif
    enableHighDpiScaling();
    QApplication app(argc, argv);

    // Set application metadata
    // Settings are kept under HKCU\Software\Team MoPaQ\MPQDraft. The 2009 version
    // used "MPQDraft for Windows" and a different layout, and its settings aren't read.
    QApplication::setOrganizationName("Team MoPaQ");
    QApplication::setApplicationName("MPQDraft");
    QApplication::setApplicationVersion(MPQDRAFT_VERSION);

    // MainWindow loads the MPQDraft/Qt translators itself (persisted choice,
    // falling back to the system locale) before building any of its UI.

    // Set the application icon (window and taskbar)
    QIcon appIcon(":/icons/mpqdraft.ico");
    app.setWindowIcon(appIcon);

    // Create and show the main window
    MainWindow mainWindow;
    mainWindow.show();

    // MPQs, plugins and folders dropped on the exe go straight to the patch wizard.
    // Other arguments are ignored, as in 2009.
    const DroppedFiles dropped = findDroppedFiles(argvInUtf8 ? utf8Arguments(argc, argv) : QApplication::arguments().mid(1));
    if (!dropped.isEmpty()) {
        QTimer::singleShot(0, &mainWindow, [&mainWindow, dropped]() {
            mainWindow.openPatchWizard(dropped);
        });
    }

    return app.exec();
}

// Entry point for integrated build (called from MPQDraft.cpp)
int runQtGui(int argc, char *argv[])
{
    return runQtGuiCore(argc, argv, true);
}

// Standalone entry point for Qt-only builds (CMake/Linux development)
#ifndef MPQDRAFT_INTEGRATED_BUILD
int main(int argc, char *argv[])
{
    return runQtGuiCore(argc, argv, false);
}
#endif
