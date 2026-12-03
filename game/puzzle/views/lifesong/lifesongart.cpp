#include "lifesongart.h"

#include "shardart.h"

#include <QFont>
#include <QPainter>
#include <QPen>

namespace {

const QRectF kRecess(44.0, 36.0, 268.0, 136.0);
const QRect kDigitDisplay(44, 222, 268, 62);
const QColor kPinkBackground(0xcc, 0x7e, 0x7c);
const QColor kOrangeBackground(0xcc, 0x51, 0x00);
const QColor kRecessBorder(0xd8, 0xd8, 0xd8);
const QColor kEmptySlot(0x00, 0x00, 0x00);
const QColor kDigitBackground(0x05, 0x05, 0x05);
const QColor kDigitText(0xd8, 0xd8, 0xd8);

} // namespace

namespace LifesongArt {

QPainterPath topSlotPath()
{
    QPainterPath path;
    path.moveTo(kRecess.topLeft());
    path.lineTo(kRecess.topRight());
    path.lineTo(kRecess.bottomRight());
    path.closeSubpath();
    return path;
}

QPainterPath bottomSlotPath()
{
    QPainterPath path;
    path.moveTo(kRecess.topLeft());
    path.lineTo(kRecess.bottomLeft());
    path.lineTo(kRecess.bottomRight());
    path.closeSubpath();
    return path;
}

QRect digitRect(int index)
{
    if (index < 0 || index >= 4)
        return {};
    const int cell = kDigitDisplay.width() / 4;
    return QRect(kDigitDisplay.left() + index * cell,
                 kDigitDisplay.top(), cell, kDigitDisplay.height());
}

QColor shardColor(const QString &itemId)
{
    if (itemId == QStringLiteral("shard_pink"))
        return ShardArt::pinkColor();
    if (itemId == QStringLiteral("shard_orange"))
        return ShardArt::orangeColor();
    return {};
}

QImage panelImage(const QString &topShard, const QString &bottomShard,
                  const QVector<int> &digits)
{
    QImage img(PanelSize, PanelSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 粉色在上、橙色在下的底板。
    p.fillRect(QRect(0, 0, PanelSize, PanelSize / 2), kPinkBackground);
    p.fillRect(QRect(0, PanelSize / 2, PanelSize, PanelSize - PanelSize / 2),
               kOrangeBackground);
    p.setPen(QPen(QColor(0x3a, 0x3a, 0x3a), 2));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(1, 1, PanelSize - 2, PanelSize - 2));

    // 空槽先铺黑，再把已经放入的碎片画到各自三角里。
    p.setPen(QPen(kRecessBorder, 2));
    p.setBrush(kEmptySlot);
    p.drawRect(kRecess);

    const QPainterPath topPath = topSlotPath();
    const QPainterPath bottomPath = bottomSlotPath();

    if (!topShard.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(shardColor(topShard));
        p.drawPath(topPath);
    }
    if (!bottomShard.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(shardColor(bottomShard));
        p.drawPath(bottomPath);
    }

    // 外框和斜分割线。分割线画在填充之后，避免被碎片颜色盖掉。
    p.setPen(QPen(kRecessBorder, 2));
    p.setBrush(Qt::NoBrush);
    p.drawRect(kRecess);
    p.drawLine(kRecess.topLeft(), kRecess.bottomRight());

    // 四位数字显示区。每个格子点击一次 +1，数字由 puzzle 管。
    p.setPen(QPen(kRecessBorder, 2));
    p.setBrush(kDigitBackground);
    p.drawRect(kDigitDisplay);

    QFont font(QStringLiteral("Times New Roman"));
    font.setPixelSize(46);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    p.setPen(kDigitText);
    for (int i = 0; i < 4; ++i) {
        const int digit = i < digits.size() ? digits.at(i) : 0;
        p.drawText(digitRect(i), Qt::AlignCenter, QString::number(digit));
    }

    return img;
}

} // namespace LifesongArt
