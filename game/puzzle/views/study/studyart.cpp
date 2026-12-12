#include "studyart.h"

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QPen>

namespace StudyArt
{
namespace
{
QColor shardFillColor(const QString &id)
{
    if (id == QLatin1String("shard_orange"))
        return QColor(0xff, 0x5c, 0x00);
    if (id == QLatin1String("shard_blue"))
        return QColor(0x00, 0x08, 0xff);
    if (id == QLatin1String("shard_pink"))
        return QColor(0xff, 0x8e, 0x8e);
    if (id == QLatin1String("shard_cyan"))
        return QColor(0x00, 0xff, 0xff);
    return QColor();
}
} // namespace

QRect recessRect()
{
    const int size = 212;
    return QRect((PanelSize - size) / 2, 28, size, size);
}

QPainterPath slotPath(int slot)
{
    const QRect r = recessRect();
    const qreal left = r.left();
    const qreal right = r.right() + 1;
    const qreal top = r.top();
    const qreal bottom = r.bottom() + 1;
    const qreal midX = (left + right) * 0.5;

    QPainterPath path;
    switch (slot) {
    case 0: // 左下三角
        path.moveTo(left, top);
        path.lineTo(left, bottom);
        path.lineTo(midX, bottom);
        path.closeSubpath();
        break;
    case 1: // 左上三角
        path.moveTo(left, top);
        path.lineTo(midX, top);
        path.lineTo(midX, bottom);
        path.closeSubpath();
        break;
    case 2: // 右上三角
        path.moveTo(midX, top);
        path.lineTo(right, top);
        path.lineTo(midX, bottom);
        path.closeSubpath();
        break;
    case 3: // 右下三角
        path.moveTo(right, top);
        path.lineTo(right, bottom);
        path.lineTo(midX, bottom);
        path.closeSubpath();
        break;
    default:
        break;
    }
    return path;
}

QRect digitRect(int index)
{
    const int group = index / 2;
    const int sub = index % 2;
    const int cellW = 39;
    const int cellH = 62;
    const int groupGap = 13;
    const int totalW = 4 * (2 * cellW) + 3 * groupGap;
    const int startX = (PanelSize - totalW) / 2;
    const int y = 274;
    const int x = startX + group * (2 * cellW + groupGap) + sub * cellW;
    return QRect(x, y, cellW, cellH);
}

QRect confirmButtonRect()
{
    const int w = 214;
    const int h = 38;
    return QRect((PanelSize - w) / 2, 360, w, h);
}

QImage panelImage(const QStringList &slots4, const QVector<int> &digits,
                  bool confirmPressed)
{
    QImage img(PanelSize, PanelSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // 1. 深青灰底板 + 细浅灰外框
    p.fillRect(QRect(0, 0, PanelSize, PanelSize), QColor(0x16, 0x20, 0x20));
    p.setPen(QPen(QColor(0x56, 0x62, 0x62), 2));
    p.setBrush(Qt::NoBrush);
    p.drawRect(1, 1, PanelSize - 2, PanelSize - 2);

    // 2. 上方黑色正方形凹槽 + 已放入的四块三角碎片
    const QRect recess = recessRect();
    p.fillRect(recess, QColor(0x02, 0x02, 0x02));

    for (int i = 0; i < SlotCount; ++i) {
        const QString id = i < slots4.size() ? slots4.at(i) : QString();
        const QColor fill = shardFillColor(id);
        if (!fill.isValid())
            continue;
        const QPainterPath path = slotPath(i);
        p.setPen(QPen(QColor(0xf0, 0xf4, 0xf4), 1.5));
        p.setBrush(fill);
        p.drawPath(path);
    }

    // 3. 8 个数字滚轮（4 组 × 2 位；前两位绿色，后六位白色）
    QFont digitFont(QStringLiteral("Consolas"));
    digitFont.setPixelSize(44);
    digitFont.setWeight(QFont::Normal);
    p.setFont(digitFont);

    for (int i = 0; i < DigitCount; ++i) {
        const QRect r = digitRect(i);
        p.fillRect(r, QColor(0x00, 0x00, 0x00));
        p.setPen(QPen(QColor(0xe6, 0xec, 0xec), 1.6));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);

        const int val = (i < digits.size()) ? digits.at(i) : 0;
        p.setPen(i < 2 ? QColor(0x00, 0xe8, 0x18) : QColor(0xf2, 0xf2, 0xf2));
        p.drawText(r, Qt::AlignCenter, QString::number(val));
    }

    // 4. 底部灰色立体确认键
    const QRect btn = confirmButtonRect();
    const QColor btnFill = confirmPressed ? QColor(0x30, 0x33, 0x34)
                                          : QColor(0x40, 0x42, 0x43);
    p.fillRect(btn, btnFill);

    const QColor hi = confirmPressed ? QColor(0x16, 0x18, 0x19)
                                     : QColor(0x7c, 0x80, 0x82);
    const QColor lo = confirmPressed ? QColor(0x6e, 0x72, 0x74)
                                     : QColor(0x10, 0x12, 0x13);
    p.setPen(QPen(hi, 2));
    p.drawLine(btn.topLeft(), btn.topRight());
    p.drawLine(btn.topLeft(), btn.bottomLeft());
    p.setPen(QPen(lo, 2));
    p.drawLine(btn.bottomLeft(), btn.bottomRight());
    p.drawLine(btn.topRight(), btn.bottomRight());

    return img;
}
}
