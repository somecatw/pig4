#include "fourcolorart.h"

#include <QLinearGradient>
#include <QPen>

namespace FourColorArt
{
bool isEditableCell(int index)
{
    return index == 2 || index == 3 || index == 5 || index == 6;
}

QRectF cellRect(int index, const QRectF &panelRect)
{
    const int row = index / GridSize;
    const int col = index % GridSize;
    const qreal pad = panelRect.width() * 0.075;
    const qreal gap = panelRect.width() * 0.012;
    const qreal size = (panelRect.width() - pad * 2.0 - gap * (GridSize - 1)) / GridSize;
    const qreal x = panelRect.left() + pad + col * (size + gap);
    const qreal y = panelRect.top() + pad + row * (size + gap);
    return QRectF(x, y, size, size);
}

void paintPanel(QPainter &painter, const QRectF &panelRect,
                const QVector<int> &board, const QList<QColor> &digitColors,
                int hoverIndex)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    // 1. 与健身室幻方相同的做旧石质外框。
    QLinearGradient bg(panelRect.topLeft(), panelRect.bottomRight());
    bg.setColorAt(0.0, QColor(0x6e, 0x70, 0x6b));
    bg.setColorAt(0.5, QColor(0x7a, 0x76, 0x6d));
    bg.setColorAt(1.0, QColor(0x66, 0x68, 0x64));
    painter.fillRect(panelRect, bg);

    painter.setPen(QPen(QColor(0xa6, 0xa8, 0xa2), 2.5));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(panelRect.adjusted(1.5, 1.5, -1.5, -1.5));

    // 2. 3×3 凹陷方格。可编辑格是纯黑底；固定格用灰色背景区分，
    //    不再用绿色倒角。真正的颜色只来自 6wcolor 的映射。
    for (int i = 0; i < CellCount; ++i) {
        const QRectF r = cellRect(i, panelRect);
        const bool editable = isEditableCell(i);
        const bool hovered = editable && (i == hoverIndex);

        const QColor cellBg = editable
            ? (hovered ? QColor(0x10, 0x16, 0x10) : QColor(0x02, 0x02, 0x02))
            : QColor(0x40, 0x40, 0x40);
        painter.fillRect(r, cellBg);

        painter.setPen(QPen(QColor(0x00, 0x00, 0x00), 2.2));
        painter.drawLine(r.topLeft(), r.topRight());
        painter.drawLine(r.topLeft(), r.bottomLeft());
        painter.setPen(QPen(QColor(0x9a, 0x9c, 0x98), 2.2));
        painter.drawLine(r.bottomLeft(), r.bottomRight());
        painter.drawLine(r.topRight(), r.bottomRight());

        const int value = (i < board.size()) ? board.at(i) : 1;
        const QColor color = (value >= 0 && value < digitColors.size())
            ? digitColors.at(value) : QColor(0x66, 0x66, 0x66);

        const qreal side = r.width() * 0.56;
        const QRectF swatch(r.center().x() - side * 0.5,
                            r.center().y() - side * 0.5,
                            side, side);
        painter.setPen(QPen(QColor(0x00, 0x00, 0x00),
                            qMax<qreal>(2.0, r.width() * 0.045)));
        painter.setBrush(color);
        painter.drawRoundedRect(swatch, r.width() * 0.03, r.width() * 0.03);
    }

    painter.restore();
}

QImage panelImage(const QVector<int> &board, const QList<QColor> &digitColors)
{
    QImage img(PanelSize, PanelSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    paintPanel(p, QRectF(0, 0, PanelSize, PanelSize), board, digitColors);
    return img;
}
}
