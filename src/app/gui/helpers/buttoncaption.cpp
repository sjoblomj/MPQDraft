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

} // namespace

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

// Renders the button caption onto a transparent canvas, mimicking the
// engraved-metal look of the original hand-drawn artwork: a bold condensed
// uppercase caption with a soft highlight sitting just beneath it. Text
// color flips to white for the pressed/active states, matching how the
// original bitmaps distinguished up vs. down. The button plate itself is
// baked into the main background image, so there is nothing to composite
// onto here beyond the caption.
QIcon buttonCaptionIcon(const QString &caption, const QSize &size)
{
    const QString label = caption.toUpper();
    const QString shownLabel = withoutMarks(label);

    QFont font("Arial");
    font.setBold(true);
    font.setStretch(QFont::SemiCondensed);
    font.setPointSizeF(12.0);

    // Shrink the caption until it fits the button, so longer translations
    // don't overflow the plate. boundingRect() (rather than horizontalAdvance())
    // is used because it measures the actual ink extents of the glyphs, which
    // for a bold font can overhang the advance width - horizontalAdvance()
    // alone let long captions like the Swedish "LADDA MPQ-PATCH" clip the plate.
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

        // Soft engraved highlight beneath the glyphs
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
