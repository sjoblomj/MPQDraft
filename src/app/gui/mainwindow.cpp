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

// English, which is the source text, and each language with an
// mpqdraft_<code>.qm, so a new language only needs a .ts file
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

    QStringList rest = codes.mid(1);
    rest.sort(Qt::CaseInsensitive);
    return QStringList{codes.first()} + rest;
}

// The language's name in the language itself, such as "svenska"
QString nativeLanguageName(const QString &code)
{
    // QLocale takes "en" for en_US, which calls itself "American English"
    if (code == QStringLiteral("en")) {
        return QStringLiteral("English");
    }

    const QString name = QLocale(code).nativeLanguageName();
    if (name.isEmpty()) {
        return code;
    }
    return name.left(1).toUpper() + name.mid(1);
}

}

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

// The language last chosen, or else the system's, or else English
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

// Installs the translators for a language, or none for "en", and remembers it.
// Returns false if it has no translation that can be loaded.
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

// The button captions are drawn as images, so they're drawn again in the new
// language. The hotkeys are the letters marked with & in them.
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

// An SVG glyph as a button's icon, engraved like the button captions (see
// buttonCaptionIcon), for a button that sits on the background image's metal
QIcon MainWindow::createSvgButtonIcon(const QString &svgPath, int size, int bottomPadding)
{
    QSvgRenderer renderer(svgPath);
    // Taller than the glyph, to have room for the highlight below it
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

    QWidget *centralWidget = new QWidget(this);

    QPixmap background(":/images/main.png");
    QPalette palette;
    palette.setBrush(QPalette::Window, background);
    centralWidget->setAutoFillBackground(true);
    centralWidget->setPalette(palette);

    // The buttons are part of the background image, and retranslateUI draws their captions
    sempqButton = new QPushButton(centralWidget);
    sempqButton->setGeometry(18, 226, 162, 33);
    sempqButton->setFlat(true);
    sempqButton->setStyleSheet("QPushButton { border: none; background: transparent; }");
    sempqButton->setIconSize(QSize(162, 33));
    connect(sempqButton, &QPushButton::clicked, this, &MainWindow::onSEMPQClicked);

    // A globe, on the metal above the SEMPQ button
    languageButton = new QPushButton(centralWidget);
    languageButton->setGeometry(18, 122, 30, 35);
    languageButton->setFlat(true);
    languageButton->setStyleSheet("QPushButton { border: none; background: transparent; }");
    languageButton->setIcon(createSvgButtonIcon(":/icons/globe.svg", 30, 5));
    languageButton->setIconSize(QSize(30, 35));
    connect(languageButton, &QPushButton::clicked, this, &MainWindow::onLanguageClicked);

    patchButton = new QPushButton(centralWidget);
    patchButton->setGeometry(240, 226, 162, 33);
    patchButton->setFlat(true);
    patchButton->setStyleSheet("QPushButton { border: none; background: transparent; }");
    patchButton->setIconSize(QSize(162, 33));
    connect(patchButton, &QPushButton::clicked, this, &MainWindow::onPatchClicked);

    setCentralWidget(centralWidget);

    retranslateUI();

    // So that no button is highlighted as MPQDraft starts
    centralWidget->setFocus();
}

// Shows the languages in a menu below the globe, and changes to the one chosen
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
    PatchWizard wizard(nullptr);
    wizard.addDroppedFiles(files);

    wizard.move(this->pos());
    this->hide();

    wizard.exec();

    // If the wizard started a game, MPQDraft stays out of the way, with nothing on screen, until it has ended
    QString warnings;
    const QString problem = wizard.waitForGame(&warnings);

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
    SEMPQWizard wizard(nullptr);

    wizard.move(this->pos());
    this->hide();

    wizard.exec();

    this->show();
}
