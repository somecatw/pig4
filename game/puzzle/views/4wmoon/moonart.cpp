#include "moonart.h"

#include "itemicons.h"

#include <QColor>
#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPolygonF>

namespace MoonArt
{
namespace
{
constexpr int FrameThickness = 16;

// 夜空盖板上的星点固定下来，避免每帧重画时闪烁。
struct Star
{
    qreal x;
    qreal y;
    qreal size;
};

const Star kStars[] = {
    {62, 62, 9},   {148, 44, 6},  {236, 64, 7},  {332, 40, 6},
    {402, 62, 5},  {96, 132, 5},  {206, 118, 8}, {270, 168, 5},
    {326, 236, 7}, {108, 268, 6}, {196, 314, 7}, {78, 344, 5},
    {556, 132, 5}, {520, 300, 6}, {286, 348, 5},
};

constexpr qreal SlotSize = 168.0;

QRectF stripRect()
{
    return QRectF(52, 88, 502, 96);
}

const QImage &moonIcon()
{
    static const QImage image = ItemIcons::moonBlockIcon();
    return image;
}

// 盖板上那个纯黑的月形凹槽：月亮积木图标染成黑色当作洞口，
// 保证凹槽和积木是同一个剪影。
const QImage &moonHoleImage()
{
    static const QImage image = [] {
        QImage hole = ItemIcons::moonBlockIcon();
        if (hole.isNull())
            return QImage();
        hole = hole.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&hole);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(hole.rect(), QColor(0x05, 0x04, 0x03));
        painter.end();
        return hole;
    }();
    return image;
}

const QImage &keyIcon()
{
    static const QImage image =
        ItemIcons::keyIcon(ItemIcons::silver(), 5);
    return image;
}

QColor segmentOn()
{
    return QColor(0x3c, 0xff, 0x54);
}

// 七段数码管的一位数字（原版密码器就是这种绿色数码管）。
// 未点亮的段直接留黑，不做“残影”，否则六位并排时会糊成一片。
void sevenSegDigit(QPainter &painter, const QRectF &box, int value)
{
    const qreal t = qMax(2.0, box.width() * 0.095);
    const qreal x0 = box.left();
    const qreal x2 = box.right();
    const qreal y0 = box.top();
    const qreal y1 = box.center().y();
    const qreal y2 = box.bottom();

    const auto horizontal = [&](qreal y, qreal xa, qreal xb) {
        return QPolygonF{
            QPointF(xa + t, y - t), QPointF(xb - t, y - t),
            QPointF(xb, y), QPointF(xb - t, y + t),
            QPointF(xa + t, y + t), QPointF(xa, y)};
    };
    const auto vertical = [&](qreal x, qreal ya, qreal yb) {
        return QPolygonF{
            QPointF(x - t, ya), QPointF(x, ya - t), QPointF(x + t, ya),
            QPointF(x + t, yb), QPointF(x, yb + t), QPointF(x - t, yb)};
    };
    const auto draw = [&](const QPolygonF &poly, bool on) {
        if (!on)
            return;
        painter.setPen(Qt::NoPen);
        painter.setBrush(segmentOn());
        painter.drawPolygon(poly);
    };

    const int v = qBound(0, value, 9);
    const bool a = v != 1 && v != 4;
    const bool b = v != 5 && v != 6;
    const bool c = v != 2;
    const bool d = v != 1 && v != 4 && v != 7;
    const bool e = v == 0 || v == 2 || v == 6 || v == 8;
    const bool f = v != 1 && v != 2 && v != 3 && v != 7;
    const bool g = v != 0 && v != 1 && v != 7;

    draw(horizontal(y0 + t, x0 + t, x2 - t), a);
    draw(horizontal(y1, x0 + t, x2 - t), g);
    draw(horizontal(y2 - t, x0 + t, x2 - t), d);
    draw(vertical(x0 + t, y0 + t, y1 - t), f);
    draw(vertical(x2 - t, y0 + t, y1 - t), b);
    draw(vertical(x0 + t, y1 + t, y2 - t), e);
    draw(vertical(x2 - t, y1 + t, y2 - t), c);
}

void sparkle(QPainter &painter, const QPointF &center, qreal size,
             const QColor &color)
{
    const qreal waist = size * 0.16;
    QPainterPath path;
    path.moveTo(center.x(), center.y() - size);
    path.lineTo(center.x() + waist, center.y() - waist);
    path.lineTo(center.x() + size, center.y());
    path.lineTo(center.x() + waist, center.y() + waist);
    path.lineTo(center.x(), center.y() + size);
    path.lineTo(center.x() - waist, center.y() + waist);
    path.lineTo(center.x() - size, center.y());
    path.lineTo(center.x() - waist, center.y() - waist);
    path.closeSubpath();

    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawPath(path);
}

void paintFrame(QPainter &painter)
{
    const QRectF outer(0, 0, CanvasWidth, CanvasHeight);
    QLinearGradient bronze(outer.topLeft(), outer.bottomRight());
    bronze.setColorAt(0.00, QColor(0x71, 0x55, 0x2c));
    bronze.setColorAt(0.22, QColor(0xbe, 0x98, 0x56));
    bronze.setColorAt(0.48, QColor(0x96, 0x73, 0x3b));
    bronze.setColorAt(0.74, QColor(0xc2, 0x9b, 0x59));
    bronze.setColorAt(1.00, QColor(0x66, 0x4c, 0x28));
    painter.fillRect(outer, bronze);

    painter.setPen(QPen(QColor(0x38, 0x28, 0x14), 2));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(outer.adjusted(1, 1, -1, -1));

    painter.setPen(QPen(QColor(0xec, 0xd2, 0x9c, 150), 2));
    painter.drawRect(innerRect().adjusted(-2, -2, 2, 2));
    painter.setPen(QPen(QColor(0x2f, 0x22, 0x11), 3));
    painter.drawRect(innerRect().adjusted(1, 1, -1, -1));
}

void paintNiche(QPainter &painter, const State &state)
{
    const QRectF r = nicheRect();
    painter.fillRect(r, QColor(0x04, 0x04, 0x04));
    painter.setPen(QPen(QColor(0x24, 0x1b, 0x11), 2));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(r.adjusted(1, 1, -1, -1));

    // 暗格里的五位密码：原版是控制室电脑的开机密码。
    QFont codeFont(QStringLiteral("Consolas"));
    codeFont.setPixelSize(34);
    codeFont.setBold(true);
    painter.setFont(codeFont);
    painter.setPen(QColor(0x3c, 0xff, 0x54));
    painter.drawText(QRectF(r.left(), r.top() + 2, r.width(), 44),
                     Qt::AlignCenter, state.code5);

    if (state.secondOpen && !state.batteryTaken) {
        static const QImage battery = ItemIcons::imageIcon("battery1.png");
        painter.drawImage(batteryRect(), battery);
        if (state.hoverBattery) {
            painter.setPen(QPen(QColor(0xff, 0xd1, 0x5c), 2));
            painter.drawRoundedRect(batteryRect().adjusted(-4, -4, 4, 4), 4, 4);
        }
    }
    if (state.keyTaken)
        return;

    const QRectF box = keyRect();
    const QImage &icon = keyIcon();
    if (!icon.isNull()) {
        // 道具图标是竖着画的钥匙；横过来靠在暗格里更像参考图。
        painter.save();
        painter.translate(box.center());
        painter.rotate(-90.0);
        const qreal side = box.width();
        painter.drawImage(QRectF(-side / 2.0, -side / 2.0, side, side), icon);
        painter.restore();
    } else {
        painter.setPen(QPen(QColor(0xc9, 0xc9, 0xc9), 4));
        painter.drawLine(box.center() - QPointF(24, 0),
                         box.center() + QPointF(20, 0));
        painter.drawEllipse(box.center() + QPointF(26, 0), 8, 8);
    }

    if (state.hoverKey) {
        painter.setPen(QPen(QColor(0xff, 0xd1, 0x5c), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box.adjusted(-5, -5, 5, 5), 4, 4);
    }
}

void paintDigitBoard(QPainter &painter, const State &state)
{
    const QRectF plate = innerRect();
    QLinearGradient olive(plate.topLeft(), plate.bottomLeft());
    olive.setColorAt(0.00, QColor(0x6c, 0x5a, 0x2b));
    olive.setColorAt(0.45, QColor(0x85, 0x70, 0x37));
    olive.setColorAt(1.00, QColor(0x5b, 0x4b, 0x24));
    painter.fillRect(plate, olive);

    painter.setPen(QPen(QColor(0x2c, 0x22, 0x10), 3));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(plate.adjusted(2, 2, -2, -2));
    painter.setPen(QPen(QColor(0xac, 0x91, 0x51), 2));
    painter.drawRect(plate.adjusted(12, 12, -12, -12));

    const QRectF strip = stripRect();
    painter.fillRect(strip, QColor(0x02, 0x09, 0x03));
    painter.setPen(QPen(QColor(0x1c, 0x2b, 0x14), 2));
    painter.drawRect(strip.adjusted(1, 1, -1, -1));

    for (int i = 0; i < DigitCount; ++i) {
        const QRectF cell = digitRect(i, 0.0);
        if (!state.secondOpen && state.hoverDigit == i) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0x2c, 0xff, 0x5a, 26));
            painter.drawRoundedRect(cell.adjusted(-4, -4, 4, 4), 3, 3);
        }
        const int value = i < state.digits.size() ? state.digits.at(i) : 0;
        sevenSegDigit(painter, cell.adjusted(5, 3, -5, -3), value);
    }
}

void paintCover(QPainter &painter, const State &state)
{
    const QRectF r = innerRect();
    QLinearGradient sky(r.topLeft(), r.bottomRight());
    sky.setColorAt(0.00, QColor(0x33, 0x25, 0x18));
    sky.setColorAt(0.52, QColor(0x54, 0x3d, 0x26));
    sky.setColorAt(1.00, QColor(0x29, 0x1e, 0x13));
    painter.fillRect(r, sky);

    // 左上方发暗的满月。
    const QPointF moonCenter(160, 156);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0xb0, 0xa1, 0x8b, 105));
    painter.drawEllipse(moonCenter, 76, 76);
    painter.setBrush(QColor(0xcf, 0xc2, 0xaa, 40));
    painter.drawEllipse(moonCenter, 58, 58);

    for (const Star &star : kStars) {
        sparkle(painter, QPointF(star.x, star.y), star.size,
                QColor(0xff, 0xf6, 0xe2, 210));
    }

    // 月形凹槽。放进去的积木和洞口共用同一个剪影。
    const QRectF slot = slotRect();
    const QImage &hole = moonHoleImage();
    if (!hole.isNull()) {
        painter.drawImage(slot, hole);
        if (state.moonInserted) {
            const QImage &moon = moonIcon();
            if (!moon.isNull())
                painter.drawImage(slot, moon);
        }
    } else if (state.moonInserted) {
        painter.setPen(QPen(QColor(0x5b, 0x3d, 0x08), 4));
        painter.setBrush(QColor(0xf2, 0xc4, 0x3c));
        painter.drawEllipse(slot.adjusted(24, 12, -34, -12));
    }

    painter.setPen(QPen(QColor(0x1a, 0x12, 0x0b), 7));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(r.adjusted(4, 4, -4, -4));
    painter.setPen(QPen(QColor(0x8c, 0x6c, 0x3f), 1));
    painter.drawRect(r.adjusted(9, 9, -9, -9));
}
} // namespace

QRectF innerRect()
{
    return QRectF(FrameThickness, FrameThickness,
                  CanvasWidth - 2 * FrameThickness,
                  CanvasHeight - 2 * FrameThickness);
}

QRectF nicheRect()
{
    return QRectF(34, 34, 538, 318);
}

QRectF slotRect()
{
    return QRectF(392, 94, SlotSize, SlotSize);
}

QRectF slotHitRect()
{
    return slotRect().adjusted(6, 6, -6, -6);
}

QRectF digitRect(int index, qreal boardSlide)
{
    return QRectF(57 + qBound(0, index, DigitCount - 1) * 86,
                  98 + boardSlide * BoardSlideDistance, 62, 76);
}

QRectF keyRect()
{
    return QRectF(233, 106, 140, 50);
}

QRectF batteryRect()
{
    return QRectF(285, 208, 36, 124);
}

void paint(QPainter &painter, const QRectF &canvas, const State &state)
{
    if (canvas.isEmpty())
        return;

    painter.save();
    painter.translate(canvas.topLeft());
    painter.scale(canvas.width() / qreal(CanvasWidth),
                  canvas.height() / qreal(CanvasHeight));
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    paintFrame(painter);

    painter.save();
    painter.setClipRect(innerRect());

    paintNiche(painter, state);

    painter.save();
    painter.translate(0.0, state.boardSlide * BoardSlideDistance);
    paintDigitBoard(painter, state);
    painter.restore();

    painter.save();
    painter.translate(0.0, state.coverSlide * CoverSlideDistance);
    paintCover(painter, state);
    painter.restore();

    painter.restore();
    painter.restore();
}

QImage panelImage(const State &state)
{
    QImage image(CanvasWidth, CanvasHeight, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    paint(painter, QRectF(0, 0, CanvasWidth, CanvasHeight), state);
    painter.end();
    return image;
}

QImage initialImage()
{
    return panelImage(State{});
}
} // namespace MoonArt
