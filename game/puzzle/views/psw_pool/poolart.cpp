#include "poolart.h"

#include "itemicons.h"
#include "keypad/keypadart.h"

#include <QFont>
#include <QPainter>

namespace {

constexpr int PanelSize = 356; // 柜内画面的设计坐标
const QColor kPanelBorder(0x41, 0x53, 0x5e);
const QRectF kCardRect(-47.0, -76.0, 94.0, 152.0);

QImage renderOpen(bool cardPresent, bool hidden)
{
    QImage img(KeypadPanelSize, KeypadPanelSize,
               QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(0x08, 0x0d, 0x12));

    QPainter p(&img);
    constexpr qreal scale = qreal(KeypadPanelSize) / PanelSize;
    p.scale(scale, scale);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    // 柜体边框和内部凹槽。
    p.setPen(QPen(kPanelBorder, 6));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(3, 3, PanelSize - 6, PanelSize - 6));
    p.setPen(QPen(QColor(0x16, 0x20, 0x28), 2));
    p.drawRect(QRectF(10, 10, PanelSize - 20, PanelSize - 20));

    const QRectF slot(102, 86, 152, 184);
    p.setPen(QPen(QColor(0x30, 0x42, 0x4e), 2));
    p.setBrush(QColor(0x0e, 0x14, 0x1b));
    p.drawRoundedRect(slot, 8, 8);

    // 原作元件 777。这里取卡后会自动关闭面板，把放大镜移到卡槽上方。
    if (hidden) {
        p.save();
        p.setBrush(Qt::NoBrush);
        const QColor ink(0x86, 0x99, 0xa3);
        p.setPen(QPen(ink, 3));
        p.drawEllipse(QPointF(178, 47), 29, 29);
        p.setPen(QPen(ink, 6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(199, 68, 210, 79);
        QFont font(QStringLiteral("Arial"));
        font.setPixelSize(21);
        p.setFont(font);
        p.drawText(QRect(149, 18, 58, 58), Qt::AlignCenter, QStringLiteral("1,2,1"));
        p.restore();
    }

    if (!cardPresent)
        return img;

    p.save();
    p.translate(PanelSize / 2.0, PanelSize / 2.0);
    p.rotate(-18.0);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 150));
    p.drawRoundedRect(kCardRect.translated(5, 7), 6, 6);

    const QImage card = ItemIcons::imageIcon(QStringLiteral("idcard.png"));
    if (!card.isNull()) {
        p.drawImage(kCardRect, card);
    } else {
        // 资源缺失时的占位卡：白底、底部红条、中间印章。
        p.setBrush(QColor(0xee, 0xee, 0xee));
        p.drawRoundedRect(kCardRect, 5, 5);
        p.setBrush(QColor(0xd8, 0x16, 0x16));
        p.drawRect(QRectF(kCardRect.left(), kCardRect.bottom() - 20,
                          kCardRect.width(), 20));
        p.setPen(QPen(QColor(0x9a, 0x9a, 0x9a), 2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QRectF(-18, -36, 36, 36));
    }

    p.restore();
    return img;
}

} // namespace

namespace PoolArt {

QImage keypadImage()
{
    return keypadPuzzleImage({}, KeypadTheme::Blue);
}

QImage openImage(bool cardPresent, bool hidden)
{
    if (hidden) {
        static const QImage withHint = renderOpen(true, true);
        static const QImage hintOnly = renderOpen(false, true);
        return cardPresent ? withHint : hintOnly;
    }
    static const QImage withCard = renderOpen(true, false);
    static const QImage withoutCard = renderOpen(false, false);
    return cardPresent ? withCard : withoutCard;
}

} // namespace PoolArt
