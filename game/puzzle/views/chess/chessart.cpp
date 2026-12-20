#include "chessart.h"
#include "itemicons.h"

#include <QPainter>
#include <QPolygonF>

namespace {

constexpr int PlayerMark = 1;
constexpr int AiMark = 2;
constexpr int BoardPixels = 384;
constexpr qreal Panel = 250.0;
constexpr qreal Cell = 60.0;

// 元件 910 中九个 b0..b8 的位置。绘制和鼠标命中共用这组坐标。
QRectF sourceCell(int index)
{
    constexpr qreal x[] = {19.0, 94.95, 170.95};
    constexpr qreal y[] = {19.0, 95.0, 171.0};
    return {x[index % 3], y[index / 3], Cell, Cell};
}

void drawCell(QPainter &p, int mark)
{
    // 元件 909 的底格常驻，左上深灰，右下亮灰。
    p.fillRect(QRectF(0, 0, Cell, Cell), Qt::black);
    p.setPen(QPen(QColor(0x66, 0x66, 0x66), 2));
    p.drawPolyline(QPolygonF{{0, Cell}, {0, 0}, {Cell, 0}});
    p.setPen(QPen(QColor(0xcc, 0xcc, 0xcc), 2));
    p.drawPolyline(QPolygonF{{Cell, 0}, {Cell, Cell}, {0, Cell}});

    if (mark == PlayerMark) {
        // _2_JingZiQi.solve 跳到第 2 帧。圆心比格子中心低半个单位。
        p.setPen(QPen(QColor(0x66, 0xff, 0), 5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(30, 30.5), 20, 20);
    } else if (mark == AiMark) {
        // 第 3 帧引用元件 908，两个实心四边形的顶点按 0.05 / 20 换算。
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::red);
        p.drawPolygon(QPolygonF{{15.55, 9.25}, {8.45, 16.3}, {43.8, 51.65}, {50.9, 44.6}});
        p.drawPolygon(QPolygonF{{44.65, 9.25}, {51.75, 16.3}, {16.4, 51.65}, {9.3, 44.6}});
    }
}

} // namespace

QSize chessBoardSize()
{
    return {BoardPixels, BoardPixels};
}

QRectF chessCellRect(int index, const QSizeF &boardSize)
{
    if (index < 0 || index >= 9)
        return {};
    return QTransform::fromScale(boardSize.width() / Panel, boardSize.height() / Panel)
        .mapRect(sourceCell(index));
}

QImage chessBoardImage(const QVector<int> &board)
{
    QImage image(chessBoardSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(0x66, 0x66, 0x66));
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.scale(image.width() / Panel, image.height() / Panel);

    // 元件 905 使用的 904.png 和电路机关的 elec1.png 是同一张底图。
    static const QImage metal = ItemIcons::imageIcon(QStringLiteral("elec1.png"));
    const QRectF panel(0, 0, Panel, Panel);
    if (!metal.isNull()) {
        p.drawImage(panel, metal);
        p.fillRect(panel, QColor(0, 0, 0, 51)); // RGB × 0.80078125
    }
    p.setPen(QPen(Qt::black, 5));
    p.drawPolyline(QPolygonF{{Panel, Panel}, {0, Panel}, {0, 0}});
    p.setPen(QPen(QColor(0xcc, 0xcc, 0xcc), 5));
    p.drawPolyline(QPolygonF{{0, 0}, {Panel, 0}, {Panel, Panel}});

    for (int i = 0; i < 9; ++i) {
        p.save();
        p.translate(sourceCell(i).topLeft());
        drawCell(p, board.value(i));
        p.restore();
    }
    return image;
}
