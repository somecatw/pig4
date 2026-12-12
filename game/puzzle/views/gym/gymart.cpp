#include "gymart.h"

#include <QFont>
#include <QLinearGradient>
#include <QPen>

namespace GymArt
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
                const QVector<int> &board, int hoverIndex)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    // 1. 做旧灰褐石质外框
    QLinearGradient bg(panelRect.topLeft(), panelRect.bottomRight());
    bg.setColorAt(0.0, QColor(0x6e, 0x70, 0x6b));
    bg.setColorAt(0.5, QColor(0x7a, 0x76, 0x6d));
    bg.setColorAt(1.0, QColor(0x66, 0x68, 0x64));
    painter.fillRect(panelRect, bg);

    painter.setPen(QPen(QColor(0xa6, 0xa8, 0xa2), 2.5));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(panelRect.adjusted(1.5, 1.5, -1.5, -1.5));

    // 2. 3×3 黑色凹陷方格
    QFont font(QStringLiteral("Consolas"));
    font.setPixelSize(qMax(24, int(panelRect.height() * 0.19)));
    font.setWeight(QFont::Normal);
    painter.setFont(font);

    for (int i = 0; i < GridSize * GridSize; ++i) {
        const QRectF r = cellRect(i, panelRect);
        const bool editable = isEditableCell(i);
        const bool hovered = editable && (i == hoverIndex);

        painter.fillRect(r, hovered ? QColor(0x10, 0x16, 0x10) : QColor(0x02, 0x02, 0x02));

        // 凹陷倒角：左上黑、右下浅灰
        painter.setPen(QPen(QColor(0x00, 0x00, 0x00), 2.2));
        painter.drawLine(r.topLeft(), r.topRight());
        painter.drawLine(r.topLeft(), r.bottomLeft());
        painter.setPen(QPen(QColor(0x9a, 0x9c, 0x98), 2.2));
        painter.drawLine(r.bottomLeft(), r.bottomRight());
        painter.drawLine(r.topRight(), r.bottomRight());

        const int val = (i < board.size()) ? board.at(i) : 1;
        painter.setPen(editable ? QColor(0x00, 0xe8, 0x10) : QColor(0xf4, 0xf4, 0xf4));
        painter.drawText(r, Qt::AlignCenter, QString::number(val));
    }

    painter.restore();
}

QImage panelImage(const QVector<int> &board)
{
    QImage img(PanelSize, PanelSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    paintPanel(p, QRectF(0, 0, PanelSize, PanelSize), board);
    return img;
}
}
