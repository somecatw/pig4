#include "shardart.h"

#include <QPainter>
#include <QPen>
#include <algorithm>
#include <cmath>

namespace ShardArt
{
namespace {

// 原版碎片是均一色；不要渐变和高光。蓝/橙使用用户指定的精确色值。
const QColor kShardPink(0xf0, 0x6e, 0xa9);
const QColor kShardBlue(0x00, 0x00, 0xff);
const QColor kShardOrange(0xff, 0x66, 0x00);
const QColor kShardCyan(0x00, 0xff, 0xff);
const QColor kShardGreen(0x00, 0xff, 0x00);
const QColor kShardPurple(0x99, 0x00, 0xff);
const QColor kShardSkyBlue(0x00, 0x66, 0xff);
const QColor kPanelPink(0xd9, 0x8c, 0x99);
const QColor kOutline(0x2c, 0x24, 0x26);

} // namespace

const QColor &pinkColor()
{
    return kShardPink;
}

const QColor &blueColor()
{
    return kShardBlue;
}

const QColor &orangeColor()
{
    return kShardOrange;
}

const QColor &cyanColor()
{
    return kShardCyan;
}

const QColor &greenColor() { return kShardGreen; }

// Flash 元件 335、337、339、341 的红黄紫绿碎片共用 1:2 的直角三角形。
static void drawTriangle(QPainter &p, const QRectF &box, const QColor &color)
{
    p.setPen(QPen(kOutline, box.height() * 0.018));
    p.setBrush(color);
    p.drawPolygon(QPolygonF{box.topLeft(), box.topRight(), box.bottomLeft()});
}

void drawGreenShard(QPainter &p, const QRectF &box)
{
    drawTriangle(p, box, kShardGreen);
}

void drawSkyBlueShard(QPainter &p, const QRectF &box)
{
    p.setPen(QPen(kOutline, box.height() * 0.035));
    p.setBrush(kShardSkyBlue);
    p.drawRect(box);
}

static QImage triangleIcon(const QColor &color)
{
    QImage img(256, 256, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    drawTriangle(p, QRectF(82, 36, 92, 184), color);
    return img;
}

QImage redIcon() { return triangleIcon(Qt::red); }
QImage yellowIcon() { return triangleIcon(Qt::yellow); }
QImage greenIcon() { return triangleIcon(kShardGreen); }
QImage purpleIcon() { return triangleIcon(kShardPurple); }

QImage skyBlueIcon()
{
    QImage img(256, 256, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    drawSkyBlueShard(p, QRectF(62, 62, 132, 132));
    return img;
}

QRectF pinkPanelTriangleBox(qreal panelSize)
{
    // 竖放的窄长三角形：高度约面板的 72%，宽度由 20° 顶角决定。
    const qreal height = panelSize * 0.72;
    const qreal width = height * std::tan(PinkAngleDegrees * 3.14159265358979 / 180.0);
    return QRectF((panelSize - width) * 0.5,
                  (panelSize - height) * 0.5,
                  width, height);
}

QPainterPath pinkPath(const QRectF &box)
{
    const qreal width = std::min(box.width(),
                                 box.height() * std::tan(PinkAngleDegrees * 3.14159265358979 / 180.0));
    const qreal height = width / std::tan(PinkAngleDegrees * 3.14159265358979 / 180.0);
    const qreal x = box.left() + (box.width() - width) * 0.5;
    const qreal y = box.top() + (box.height() - height) * 0.5;

    // 左边竖直、底边水平、斜边在右，小角在顶部。
    QPainterPath path;
    path.moveTo(x, y);
    path.lineTo(x, y + height);
    path.lineTo(x + width, y + height);
    path.closeSubpath();
    return path;
}

QImage shardIcon(const QColor &color, int size)
{
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal margin = size * 0.14;
    const QRectF box(margin, margin, size - margin * 2, size - margin * 2);
    const QPainterPath path = pinkPath(box);

    painter.setPen(QPen(kOutline, std::max(2.0, size * 0.014),
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(color);
    painter.drawPath(path);
    return img;
}

QImage pinkIcon(int size)
{
    return shardIcon(kShardPink, size);
}

QImage pinkPanelImage(bool filled, int size)
{
    QImage img(size, size, QImage::Format_ARGB32);
    img.fill(Qt::transparent);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF panelRect(1, 1, size - 2, size - 2);
    painter.setPen(QPen(QColor(0xf2, 0xe7, 0xe9), 2));
    painter.setBrush(kPanelPink);
    painter.drawRect(panelRect);

    const QPainterPath path = pinkPath(pinkPanelTriangleBox(size));
    if (filled) {
        painter.setPen(QPen(kOutline, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(kShardPink);
        painter.drawPath(path);
    } else {
        painter.setPen(QPen(kOutline, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(QColor("#000000"));
        painter.drawPath(path);
    }

    return img;
}

} // namespace ShardArt
