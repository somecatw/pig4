#include "colorboardart.h"

#include <QPainter>
#include <QPen>
#include <QRectF>

#include <algorithm>

namespace ColorBoardArt
{

QList<QColor> palette()
{
    return {
        QColor(0xff, 0x00, 0x00), // 红
        QColor(0x00, 0xff, 0x00), // 绿
        QColor(0x00, 0x00, 0xff), // 蓝
        QColor(0xff, 0x00, 0xff), // 品红
        QColor(0xff, 0xff, 0x00), // 黄
        QColor(0x00, 0xff, 0xff), // 青
        QColor(0xff, 0xff, 0xff), // 白
        QColor(0xff, 0x99, 0x00), // 橙
        QColor(0x99, 0x00, 0xff), // 紫
        QColor(0x66, 0x66, 0x66), // 灰
    };
}

QList<QColor> defaultDigitColors()
{
    // 对应 6wcolor.png：
    // 0:黄 1:青 2:紫 3:灰 4:品红 5:橙 6:白 7:蓝 8:红 9:绿
    return {
        QColor(0xff, 0xff, 0x00), // 0
        QColor(0x00, 0xff, 0xff), // 1
        QColor(0x99, 0x00, 0xff), // 2
        QColor(0x66, 0x66, 0x66), // 3
        QColor(0xff, 0x00, 0xff), // 4
        QColor(0xff, 0x99, 0x00), // 5
        QColor(0xff, 0xff, 0xff), // 6
        QColor(0x00, 0x00, 0xff), // 7
        QColor(0xff, 0x00, 0x00), // 8
        QColor(0x00, 0xff, 0x00), // 9
    };
}

QList<int> defaultSlotDigits()
{
    return {8, 7, 1, 4, 3, 2, 0, 5, 6, 9};
}

namespace
{

void drawSymbol(QPainter &painter, const QRectF &cell, int digit,
                const QColor &color, qreal strokeW)
{
    const qreal xL = cell.left();
    const qreal xR = cell.right();
    const qreal xMid = cell.center().x();
    const qreal w = cell.width();
    const qreal yT = cell.top();
    const qreal h = cell.height();

    QPen linePen(color, strokeW, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin);
    painter.setPen(linePen);
    painter.setBrush(Qt::NoBrush);

    // 左右两条竖线
    painter.drawLine(QPointF(xL, yT), QPointF(xL, yT + h));
    painter.drawLine(QPointF(xR, yT), QPointF(xR, yT + h));

    const qreal dotR = w * 0.19;
    const qreal tickLen = w * 0.44;
    const qreal yTop = yT + h * 0.24;
    const qreal yMid = yT + h * 0.50;
    const qreal yBot = yT + h * 0.76;
    const qreal yTickTop = yT + h * 0.16;
    const qreal yTickBot = yT + h * 0.84;

    auto drawDot = [&](qreal cx, qreal cy) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(cx, cy), dotR, dotR);
    };

    auto drawLeftTick = [&](qreal y) {
        painter.setPen(linePen);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(xL, y), QPointF(xL + tickLen, y));
    };

    auto drawRightTick = [&](qreal y) {
        painter.setPen(linePen);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(xR - tickLen, y), QPointF(xR, y));
    };

    switch (digit) {
    case 0:
        drawDot(xMid, yMid);
        break;
    case 1:
        break;
    case 2:
        drawLeftTick(yTickTop);
        drawRightTick(yTickBot);
        break;
    case 3:
        drawLeftTick(yTickTop);
        drawLeftTick(yTickBot);
        break;
    case 4:
        drawDot(xMid, yTop);
        drawDot(xL + dotR + strokeW * 0.35, yT + h * 0.86);
        break;
    case 5:
        drawRightTick(yTickTop);
        drawLeftTick(yTickBot);
        break;
    case 6:
        drawRightTick(yTickTop);
        drawDot(xMid, yBot);
        break;
    case 7:
        drawDot(xL + dotR + strokeW * 0.35, yT + h * 0.86);
        break;
    case 8:
        drawDot(xMid, yTop);
        drawDot(xMid, yT + h * 0.64);
        break;
    case 9:
        drawDot(xMid, yTop);
        drawLeftTick(yTickBot);
        break;
    default:
        break;
    }
}

} // namespace

void paintBoard(QPainter &painter, const QRectF &rect,
                const QList<QColor> &digitColors,
                const QList<int> &slotDigits)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QList<QColor> colors =
        digitColors.size() == DigitCount ? digitColors : defaultDigitColors();
    const QList<int> digits =
        slotDigits.size() == DigitCount ? slotDigits : defaultSlotDigits();

    const qreal side = std::min(rect.width(), rect.height());
    const QRectF board(rect.center().x() - side * 0.5,
                       rect.center().y() - side * 0.5,
                       side, side);

    // 棕色木框 + 纯黑底板
    const qreal frameW = side * 0.028;
    painter.fillRect(board, QColor(0x5c, 0x43, 0x2d));
    const QRectF inner = board.adjusted(frameW, frameW, -frameW, -frameW);
    painter.fillRect(inner, Qt::black);

    // 3 列 10 格固定几何位置：中列 4 格、左列 3 格、右列 3 格
    const qreal cellW = inner.width() * 0.102;
    const qreal cellH = inner.height() * 0.172;
    const qreal topY = inner.top() + inner.height() * 0.145;
    const qreal strokeW = std::max(2.0, side * 0.011);

    const qreal colCenters[3] = {
        inner.left() + inner.width() * 0.215,
        inner.left() + inner.width() * 0.495,
        inner.left() + inner.width() * 0.775,
    };

    struct SlotPos {
        int col;
        int row;
    };
    static constexpr SlotPos kSlots[DigitCount] = {
        {1, 0},
        {0, 1}, {1, 1}, {2, 1},
        {0, 2}, {1, 2}, {2, 2},
        {0, 3}, {1, 3}, {2, 3},
    };

    for (int i = 0; i < DigitCount; ++i) {
        const int digit = digits[i];
        if (digit < 0 || digit >= DigitCount)
            continue;
        const QRectF cell(colCenters[kSlots[i].col] - cellW * 0.5,
                          topY + kSlots[i].row * cellH,
                          cellW, cellH);
        drawSymbol(painter, cell, digit, colors[digit], strokeW);
    }

    painter.restore();
}

QImage panelImage(const QList<QColor> &digitColors,
                  const QList<int> &slotDigits, const QSize &size)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    paintBoard(p, QRectF(0, 0, size.width(), size.height()),
               digitColors, slotDigits);
    return img;
}

} // namespace ColorBoardArt
