#include "app/gui/main_gui.h"
#include <QApplication>
#include <QMessageBox>
#include <QIcon>
#include <QTimer>
#include "app/gui/mainwindow.h"
#include "app/gui/helpers/highdpi.h"
#include "version.h"
#include "core/System.h"

// What the GUI writes with qDebug and the like goes to the debug log too, when it's on
static void writeToDebugLog(QtMsgType, const QMessageLogContext &, const QString &message)
{
    writeDebugLog(message.toLocal8Bit().toStdString());
}

// argvInUtf8 is whether argv is in UTF-8, as MPQDraft.cpp's WinMain makes it,
// rather than as the C runtime gives it to main
static int runQtGuiCore(int argc, char *argv[], bool argvInUtf8)
{
    // The debug log, turned on with MPQDRAFT_DEBUG_LOG, which the games started get too
    if (openDebugLog("MPQDraft")) {
        qInstallMessageHandler(writeToDebugLog);
        writeDebugLog(std::string("MPQDraft, version ") + MPQDRAFT_VERSION);
    }
    struct LogCloser
    {
        ~LogCloser() { closeDebugLog(); }
    } closeLog;
    enableHighDpiScaling();
    QApplication app(argc, argv);

    // The settings are under HKCU\Software\Team MoPaQ\MPQDraft. The 2009 version's,
    // under "MPQDraft for Windows", have another layout, and aren't read.
    QApplication::setOrganizationName("Team MoPaQ");
    QApplication::setApplicationName("MPQDraft");
    QApplication::setApplicationVersion(MPQDRAFT_VERSION);

    QIcon appIcon(":/icons/mpqdraft.ico");
    app.setWindowIcon(appIcon);

    MainWindow mainWindow;
    mainWindow.show();

    // Other arguments than MPQs, plugins and folders are ignored
    const DroppedFiles dropped = findDroppedFiles(argvInUtf8 ? utf8Arguments(argc, argv) : QApplication::arguments().mid(1));
    if (!dropped.isEmpty()) {
        QTimer::singleShot(0, &mainWindow, [&mainWindow, dropped]() {
            mainWindow.openPatchWizard(dropped);
        });
    }

    return app.exec();
}

// For MPQDraft.exe, whose main is in MPQDraft.cpp
int runQtGui(int argc, char *argv[])
{
    return runQtGuiCore(argc, argv, true);
}

// The GUI on its own, for development on Linux
#ifndef MPQDRAFT_INTEGRATED_BUILD
int main(int argc, char *argv[])
{
    return runQtGuiCore(argc, argv, false);
}
#endif
