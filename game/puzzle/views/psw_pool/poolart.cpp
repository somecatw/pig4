#include "poolart.h"

#include "itemicons.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>

namespace {

constexpr int kMargin = 18;
constexpr int kSpacing = 10;
constexpr int kKeySize = 100;

const QColor kPanelBackground(0x25, 0x3a, 0x48);
const QColor kPanelBorder(0x41, 0x53, 0x5e);
const QColor kKeyBackground(0x3f, 0x5d, 0x71);
const QColor kKeyBorder(0xcc, 0xcc, 0xcc);
const QColor kKeyNumber(0xb4, 0xbc, 0xc3);

const QRectF kCardRect(-47.0, -76.0, 94.0, 152.0);

QImage renderOpen(bool cardPresent)
{
    QImage img(PoolArt::PanelSize, PoolArt::PanelSize,
               QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(0x08, 0x0d, 0x12));

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 柜体边框和内部凹槽。
    p.setPen(QPen(kPanelBorder, 6));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(3, 3, PoolArt::PanelSize - 6, PoolArt::PanelSize - 6));
    p.setPen(QPen(QColor(0x16, 0x20, 0x28), 2));
    p.drawRect(QRectF(10, 10, PoolArt::PanelSize - 20, PoolArt::PanelSize - 20));

    const QRectF slot(102, 86, 152, 184);
    p.setPen(QPen(QColor(0x30, 0x42, 0x4e), 2));
    p.setBrush(QColor(0x0e, 0x14, 0x1b));
    p.drawRoundedRect(slot, 8, 8);

    if (!cardPresent)
        return img;

    p.save();
    p.translate(PoolArt::PanelSize / 2.0, PoolArt::PanelSize / 2.0);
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
    static const QImage image = [] {
        QImage img(PanelSize, PanelSize, QImage::Format_ARGB32_Premultiplied);
        img.fill(kPanelBackground);

        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);

        p.setPen(QPen(kPanelBorder, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(1, 1, PanelSize - 2, PanelSize - 2));

        QFont font(QStringLiteral("Times New Roman"));
        font.setPixelSize(46);
        font.setWeight(QFont::DemiBold);
        p.setFont(font);

        for (int i = 0; i < 9; ++i) {
            const QRect rect = keyRect(i);

            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 180));
            p.drawRect(rect.translated(3, 3));
            p.setBrush(kKeyBackground);
            p.drawRect(rect);

            p.setPen(QPen(kKeyBorder, 2));
            p.setBrush(Qt::NoBrush);
            p.drawRect(rect.adjusted(1, 1, -1, -1));

            p.setPen(kKeyNumber);
            p.drawText(rect, Qt::AlignCenter, QString::number(i + 1));
        }

        return img;
    }();
    return image;
}

QImage openImage(bool cardPresent)
{
    static const QImage withCard = renderOpen(true);
    static const QImage withoutCard = renderOpen(false);
    return cardPresent ? withCard : withoutCard;
}

QRect keyRect(int index)
{
    if (index < 0 || index >= 9)
        return {};
    const int row = index / 3;
    const int col = index % 3;
    return QRect(kMargin + col * (kKeySize + kSpacing),
                 kMargin + row * (kKeySize + kSpacing),
                 kKeySize, kKeySize);
}

} // namespace PoolArt
