#include "app/gui/helpers/buttoncaption.h"
#include <QFont>
#include <QFontMetrics>
#include <QKeySequence>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>

namespace {

// The caption as it's shown, with && as the & it stands for
QString withoutMarks(const QString &caption)
{
    QString shown;
    for (int i = 0; i < caption.size(); i++) {
        if (caption[i] == '&' && ++i == caption.size()) {
            break;
        }
        shown += caption[i];
    }
    return shown;
}

}

int captionKey(const QString &caption)
{
    const QKeySequence mnemonic = QKeySequence::mnemonic(caption);
    if (mnemonic.isEmpty()) {
        return 0;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return mnemonic[0].key();
#else
    return mnemonic[0] & ~Qt::KeyboardModifierMask;
#endif
}

QString plainCaption(const QString &caption)
{
    static const QRegularExpression hotkeyInBrackets(QStringLiteral("\\s*\\(&[^&]\\)"));
    QString plain = caption;
    return withoutMarks(plain.remove(hotkeyInBrackets));
}

// Draws the caption as the hand-drawn buttons of 2009 had it, engraved in metal:
// bold, with a soft highlight just beneath it, and white when pressed or active.
// The button itself is part of the main background image.
QIcon buttonCaptionIcon(const QString &caption, const QSize &size)
{
    const QString label = caption.toUpper();
    const QString shownLabel = withoutMarks(label);

    QFont font("Arial");
    font.setBold(true);
    font.setStretch(QFont::SemiCondensed);
    font.setPointSizeF(12.0);

    // A long translation is shrunk to fit. boundingRect() has the ink of the
    // glyphs, which for a bold font can be wider than horizontalAdvance().
    const int maxTextWidth = size.width() - 12;
    QFontMetrics metrics(font);
    while (metrics.boundingRect(shownLabel).width() > maxTextWidth && font.pointSizeF() > 5.0) {
        font.setPointSizeF(font.pointSizeF() - 0.5);
        metrics = QFontMetrics(font);
    }

    auto renderState = [&](const QColor &textColor) {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::TextAntialiasing);
        painter.setFont(font);

        const QRect rect = pixmap.rect();

        painter.setPen(QColor(226, 226, 226));
        painter.drawText(rect.translated(0, 2), Qt::AlignCenter | Qt::TextShowMnemonic, label);

        painter.setPen(textColor);
        painter.drawText(rect, Qt::AlignCenter | Qt::TextShowMnemonic, label);
        return pixmap;
    };

    QIcon icon;
    icon.addPixmap(renderState(QColor(14, 14, 14)), QIcon::Normal);
    const QPixmap pressed = renderState(Qt::white);
    icon.addPixmap(pressed, QIcon::Active);
    icon.addPixmap(pressed, QIcon::Selected);
    return icon;
}
