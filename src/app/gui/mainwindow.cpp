/*
    MainWindow - Main menu for MPQDraft

    Provides two main options:
    1. Load MPQs and Patch - Opens the patch wizard
    2. Create Self-Executing MPQ - Opens the SEMPQ wizard
*/

#include "app/gui/mainwindow.h"
#include "app/gui/helpers/appsettings.h"
#include "app/gui/helpers/buttoncaption.h"
#include "app/gui/patchwizard.h"
#include "app/gui/sempqwizard.h"
#include "app/gui/helpers/qttranslations.h"
#include "core/PluginManager.h"
#include "core/PluginLoader.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPainter>
#include <QMessageBox>
#include <QKeyEvent>
#include <QSvgRenderer>
#include <QApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QDir>
#include <QFileInfo>
#include <QMenu>
#include <QActionGroup>

namespace {

// Every language MPQDraft can be shown in: English (the untranslated source
// text) plus whichever mpqdraft_<code>.qm translation files are found. New
// languages therefore just need a .ts file added under translations/ - no
// code changes here.
QStringList availableLanguageCodes()
{
    QStringList codes = {QStringLiteral("en")};

    const QStringList searchDirs = {
        QApplication::applicationDirPath(),
        QApplication::applicationDirPath() + "/translations",
        QStringLiteral(":/translations"),
    };
    for (const QString &dirPath : searchDirs) {
        const QDir dir(dirPath);
        const QStringList files = dir.entryList({QStringLiteral("mpqdraft_*.qm")}, QDir::Files);
        for (const QString &file : files) {
            const QString base = QFileInfo(file).completeBaseName();
            const QString code = base.mid(QStringLiteral("mpqdraft_").length());
            if (!code.isEmpty() && !codes.contains(code)) {
                codes.append(code);
            }
        }
    }

    // Keep English first, then the rest alphabetically for a stable menu order
    QStringList rest = codes.mid(1);
    rest.sort(Qt::CaseInsensitive);
    return QStringList{codes.first()} + rest;
}

// Language names are shown in their own language regardless of the current
// UI language (e.g. "svenska" stays "svenska" even when the UI is in Korean)
QString nativeLanguageName(const QString &code)
{
    // "en" is our own fixed entry for the untranslated source text, not a
    // real translation, so it isn't tied to any territory. QLocale always
    // resolves a bare "en" to a concrete one anyway (en_US), whose CLDR
    // self-name is disambiguated as "American English" rather than plain
    // "English" - so special-case it instead of asking QLocale.
    if (code == QStringLiteral("en")) {
        return QStringLiteral("English");
    }

    const QString name = QLocale(code).nativeLanguageName();
    if (name.isEmpty()) {
        return code;
    }
    return name.left(1).toUpper() + name.mid(1);
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    initLanguage();
    setupUI();
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    const int key = event->key();
    if (key == Qt::Key_Escape) {
        close();
    } else if (key != 0 && key == patchKey) {
        onPatchClicked();
    } else if (key != 0 && key == sempqKey) {
        onSEMPQClicked();
    } else {
        QMainWindow::keyPressEvent(event);
    }
}

// Picks the startup language: whatever was last chosen (persisted via
// QSettings), falling back to the system locale, falling back to English if
// neither is one of the languages we actually have a translation for.
void MainWindow::initLanguage()
{
    const QStringList available = availableLanguageCodes();

    QString code = AppSettings::language();
    if (code.isEmpty() || !available.contains(code)) {
        code = QLocale().name().left(2);
    }
    if (!available.contains(code)) {
        code = QStringLiteral("en");
    }

    loadLanguage(code);
}

// Swaps in the translators for the given language code (installing none for
// "en", since that's the untranslated source text) and remembers the choice
// for next launch. Returns false if a non-English code couldn't be loaded.
bool MainWindow::loadLanguage(const QString &code)
{
    qApp->removeTranslator(&qtTranslator);
    qApp->removeTranslator(&appTranslator);

    bool ok = true;
    if (code != QStringLiteral("en")) {
        // Qt's own translations for standard dialogs (QFileDialog, QMessageBox, ...),
        // embedded in the exe, or else from Qt's installation
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const QString installedQtTranslations = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
#else
        const QString installedQtTranslations = QLibraryInfo::location(QLibraryInfo::TranslationsPath);
#endif
        if (loadQtTranslator(qtTranslator, code, QStringLiteral(EMBEDDED_QT_TRANSLATIONS))
            || loadQtTranslator(qtTranslator, code, installedQtTranslations)) {
            qApp->installTranslator(&qtTranslator);
        }

        const QString translationFile = QStringLiteral("mpqdraft_%1").arg(code);
        const QStringList searchPaths = {
            QApplication::applicationDirPath(),
            QApplication::applicationDirPath() + "/translations",
            QStringLiteral(":/translations"),
        };

        ok = false;
        for (const QString &path : searchPaths) {
            if (appTranslator.load(translationFile, path)) {
                qApp->installTranslator(&appTranslator);
                ok = true;
                break;
            }
        }
    }

    currentLanguageCode = code;

    // Plugins are told the language too, for their own messages
    SetPluginLanguage(code.toStdString().c_str());

    AppSettings::setLanguage(code);

    return ok;
}

// Re-applies tr() everywhere this window doesn't get it for free: the button
// captions are baked into pixmaps rather than plain widget text, so they
// need to be redrawn after a language switch. The hotkeys are the letters
// marked with & in the captions, so each translation has its own.
void MainWindow::retranslateUI()
{
    setWindowTitle(tr("MPQDraft"));

    const QString sempqCaption = tr("Create SE&MPQ");
    sempqKey = captionKey(sempqCaption);
    sempqButton->setIcon(buttonCaptionIcon(sempqCaption, QSize(162, 33)));
    sempqButton->setAccessibleName(plainCaption(sempqCaption));
    sempqButton->setAccessibleDescription(tr("Create a Self-Executing MPQ file"));
    sempqButton->setToolTip(tr("Create a Self-Executing MPQ file"));

    const QString patchCaption = tr("Load MPQ &Patch");
    patchKey = captionKey(patchCaption);
    patchButton->setIcon(buttonCaptionIcon(patchCaption, QSize(162, 33)));
    patchButton->setAccessibleName(plainCaption(patchCaption));
    patchButton->setAccessibleDescription(tr("Launch a game with MPQ patches or plugins"));
    patchButton->setToolTip(tr("Launch a game with MPQ patches or plugins"));

    languageButton->setAccessibleName(tr("Select Language"));
    languageButton->setAccessibleDescription(tr("Choose the application language"));
    languageButton->setToolTip(tr("Select Language"));
}

// Rasterizes an SVG glyph and gives it the same engraved-metal treatment as
// buttonCaptionIcon: a soft light offset copy sitting beneath a dark (or, when
// pressed, white) main copy. Used for icon-only buttons that sit directly on
// top of a metal patch baked into the background image, so there is no
// separate button bitmap to composite onto.
QIcon MainWindow::createSvgButtonIcon(const QString &svgPath, int size, int bottomPadding)
{
    QSvgRenderer renderer(svgPath);
    // The canvas is taller than the glyph itself so the offset highlight
    // below it (see renderState) has room to render without being clipped.
    QPixmap glyph(size, size + bottomPadding);
    glyph.fill(Qt::transparent);
    QPainter glyphPainter(&glyph);
    glyphPainter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&glyphPainter, QRect(0, 0, size, size));
    glyphPainter.end();

    auto tint = [&](const QColor &color) {
        QPixmap tinted(glyph.size());
        tinted.fill(Qt::transparent);
        QPainter painter(&tinted);
        painter.drawPixmap(0, 0, glyph);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(tinted.rect(), color);
        painter.end();
        return tinted;
    };

    auto renderState = [&](const QColor &color) {
        QPixmap pixmap(glyph.size());
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);

        // Soft engraved highlight beneath the glyph
        painter.drawPixmap(0, 2, tint(QColor(226, 226, 226)));

        painter.drawPixmap(0, 0, tint(color));
        painter.end();
        return pixmap;
    };

    QIcon icon;
    icon.addPixmap(renderState(QColor(14, 14, 14)), QIcon::Normal);
    const QPixmap pressed = renderState(Qt::white);
    icon.addPixmap(pressed, QIcon::Active);
    icon.addPixmap(pressed, QIcon::Selected);
    return icon;
}

void MainWindow::setupUI()
{
    setFixedSize(420, 273);

    // Create central widget with background image
    QWidget *centralWidget = new QWidget(this);

    // Set background image
    QPixmap background(":/images/main.png");
    QPalette palette;
    palette.setBrush(QPalette::Window, background);
    centralWidget->setAutoFillBackground(true);
    centralWidget->setPalette(palette);

    // SEMPQ button (left button); its caption is drawn by retranslateUI()
    // below, since the plate itself is baked into the background image
    sempqButton = new QPushButton(centralWidget);
    sempqButton->setGeometry(18, 226, 162, 33);
    sempqButton->setFlat(true);
    sempqButton->setStyleSheet("QPushButton { border: none; background: transparent; }");
    sempqButton->setIconSize(QSize(162, 33));
    connect(sempqButton, &QPushButton::clicked, this, &MainWindow::onSEMPQClicked);

    // Language button (globe icon, sits on the metal patch above the SEMPQ button)
    languageButton = new QPushButton(centralWidget);
    languageButton->setGeometry(18, 122, 30, 35);
    languageButton->setFlat(true);
    languageButton->setStyleSheet("QPushButton { border: none; background: transparent; }");
    languageButton->setIcon(createSvgButtonIcon(":/icons/globe.svg", 30, 5));
    languageButton->setIconSize(QSize(30, 35));
    connect(languageButton, &QPushButton::clicked, this, &MainWindow::onLanguageClicked);

    // Patch button (right button)
    patchButton = new QPushButton(centralWidget);
    patchButton->setGeometry(240, 226, 162, 33);
    patchButton->setFlat(true);
    patchButton->setStyleSheet("QPushButton { border: none; background: transparent; }");
    patchButton->setIconSize(QSize(162, 33));
    connect(patchButton, &QPushButton::clicked, this, &MainWindow::onPatchClicked);

    setCentralWidget(centralWidget);

    retranslateUI();

    // Clear focus so no button is highlighted on startup
    centralWidget->setFocus();
}

// Shows the language picker below the globe button; selecting an entry
// switches the running app's language immediately.
void MainWindow::onLanguageClicked()
{
    QMenu menu(this);
    QActionGroup *group = new QActionGroup(&menu);
    group->setExclusive(true);

    for (const QString &code : availableLanguageCodes()) {
        QAction *action = menu.addAction(nativeLanguageName(code));
        action->setCheckable(true);
        action->setChecked(code == currentLanguageCode);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [this, code]() {
            if (code != currentLanguageCode) {
                loadLanguage(code);
                retranslateUI();
            }
        });
    }

    menu.exec(languageButton->mapToGlobal(QPoint(0, languageButton->height())));
}

void MainWindow::onPatchClicked()
{
    openPatchWizard(DroppedFiles());
}

void MainWindow::openPatchWizard(const DroppedFiles &files)
{
    // Create wizard without parent so it gets its own taskbar entry on Windows
    PatchWizard wizard(nullptr);
    wizard.addDroppedFiles(files);

    // Position wizard at main window location and hide main window
    wizard.move(this->pos());
    this->hide();

    wizard.exec();

    // If the wizard started a game, MPQDraft stays out of the way, with nothing on screen, until it has ended
    QString warnings;
    const QString problem = wizard.waitForGame(&warnings);

    // Show main window again after wizard closes
    this->show();

    // The plugins' warnings, such as parts of a mod they skipped, which the command line prints too
    const QString warned = PatchWizard::tr("The plugins warned of this in the game:\n\n%1").arg(warnings);
    if (!problem.isEmpty()) {
        QMessageBox::critical(this, PatchWizard::tr("Error"), warnings.isEmpty() ? problem : problem + "\n\n" + warned);
    } else if (!warnings.isEmpty()) {
        QMessageBox::warning(this, PatchWizard::tr("Plugin Warnings"), warned);
    }
}

void MainWindow::onSEMPQClicked()
{
    // Create wizard without parent so it gets its own taskbar entry on Windows
    SEMPQWizard wizard(nullptr);

    // Position wizard at main window location and hide main window
    wizard.move(this->pos());
    this->hide();

    wizard.exec();

    // Show main window again after wizard closes
    this->show();
}
