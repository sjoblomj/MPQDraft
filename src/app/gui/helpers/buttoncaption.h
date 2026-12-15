/*
    The main window's button captions, which are drawn as images. As in other
    buttons' texts, an & comes before the letter that's the button's hotkey, so
    each translation has its own.
*/

#ifndef BUTTONCAPTION_H
#define BUTTONCAPTION_H

#include <QIcon>
#include <QSize>
#include <QString>

// The key (Qt::Key) of the caption's hotkey, or 0 if it has none
int captionKey(const QString &caption);

// The caption without its hotkey's mark, and without a hotkey in brackets
// after it, as in the Korean and Chinese translations: "SEMPQ 생성(&M)"
QString plainCaption(const QString &caption);

// The caption as a button's icon, with its hotkey underlined
QIcon buttonCaptionIcon(const QString &caption, const QSize &size);

#endif // BUTTONCAPTION_H
