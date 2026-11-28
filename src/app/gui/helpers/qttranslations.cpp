#include "app/gui/helpers/qttranslations.h"
#include <QLocale>
#include <QTranslator>

bool loadQtTranslator(QTranslator &translator, const QString &code, const QString &directory)
{
    // Most languages have Qt's translations split by module, of which MPQDraft
    // only needs qtbase. Others, such as Swedish, only have them in one file.
    const QLocale locale(code);
    for (const QString &name : {QStringLiteral("qtbase"), QStringLiteral("qt")}) {
        if (translator.load(locale, name, QStringLiteral("_"), directory))
            return true;
    }
    return false;
}
