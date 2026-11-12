#ifndef QTTRANSLATIONS_H
#define QTTRANSLATIONS_H

#include <QString>

class QTranslator;

// Where the build puts Qt's own translations inside the exe
#define EMBEDDED_QT_TRANSLATIONS ":/qt-translations"

// Loads Qt's own translations (for standard buttons and dialogs) for a language
// code such as "sv", from the given folder. Returns false if there are none.
bool loadQtTranslator(QTranslator &translator, const QString &code, const QString &directory);

#endif // QTTRANSLATIONS_H
