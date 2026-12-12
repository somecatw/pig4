#include "billardart.h"

#include <QFont>
#include <QLinearGradient>
#include <QPen>

namespace BillardArt
{
QRectF cellRect(int row, int col, const QRectF &panelRect)
{
    const qreal padX = panelRect.width() * 0.125;
    const qreal padTop = panelRect.height() * 0.088;
    const qreal padBottom = panelRect.height() * 0.078;
    const qreal gapX = panelRect.width() * 0.016;
    const qreal gapY = panelRect.height() * 0.022;

    const qreal availW = panelRect.width() - padX * 2.0 - gapX * (GridSize - 1);
    const qreal availH = panelRect.height() - padTop - padBottom - gapY * (GridSize - 1);
    const qreal cellW = availW / GridSize;
    const qreal cellH = availH / GridSize;

    const qreal x = panelRect.left() + padX + col * (cellW + gapX);
    const qreal y = panelRect.top() + padTop + row * (cellH + gapY);
    return QRectF(x, y, cellW, cellH);
}

void paintPanel(QPainter &painter, const QRectF &panelRect,
                const QStringList &words,
                int flashRow, int flashCol,
                int hoverRow, int hoverCol)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    // 1. 橙棕色金属/木纹纵向渐变背景
    QLinearGradient bg(panelRect.topLeft(), panelRect.bottomLeft());
    bg.setColorAt(0.00, QColor(0x8c, 0x45, 0x05));
    bg.setColorAt(0.28, QColor(0xe0, 0x72, 0x00));
    bg.setColorAt(0.55, QColor(0x9a, 0x48, 0x03));
    bg.setColorAt(0.82, QColor(0x5a, 0x2a, 0x02));
    bg.setColorAt(1.00, QColor(0x28, 0x12, 0x01));
    painter.fillRect(panelRect, bg);

    // 细腻纵向拉丝纹理
    painter.save();
    painter.setClipRect(panelRect);
    const int stripes = 48;
    const qreal stripeW = panelRect.width() / stripes;
    for (int i = 0; i < stripes; ++i) {
        const int alpha = (i % 3 == 0) ? 18 : ((i % 2 == 0) ? 10 : 6);
        const QColor c = (i % 2 == 0) ? QColor(255, 190, 90, alpha)
                                      : QColor(20, 8, 0, alpha + 8);
        painter.fillRect(QRectF(panelRect.left() + i * stripeW, panelRect.top(),
                                stripeW * 0.65, panelRect.height()), c);
    }
    painter.restore();

    // 外边框（亮橙色细框）
    const qreal borderW = qMax<qreal>(2.0, panelRect.width() * 0.009);
    painter.setPen(QPen(QColor(0xf0, 0x8a, 0x18), borderW));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(panelRect.adjusted(borderW * 0.5, borderW * 0.5,
                                        -borderW * 0.5, -borderW * 0.5));

    // 2. 4×4 圆角黑色字母键
    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPixelSize(qMax(14, int(panelRect.height() * 0.095)));
    font.setWeight(QFont::Normal);
    painter.setFont(font);

    for (int r = 0; r < GridSize; ++r) {
        for (int c = 0; c < GridSize; ++c) {
            const QRectF cell = cellRect(r, c, panelRect);
            const qreal radius = qMin(cell.width(), cell.height()) * 0.34;
            const bool flashed = (r == flashRow && c == flashCol);
            const bool hovered = (r == hoverRow && c == hoverCol);

            // 外圈金色高光描边
            QLinearGradient rimGrad(cell.topLeft(), cell.bottomLeft());
            if (flashed) {
                rimGrad.setColorAt(0.0, QColor(0xff, 0x99, 0x77));
                rimGrad.setColorAt(0.5, QColor(0xcc, 0x33, 0x22));
                rimGrad.setColorAt(1.0, QColor(0x55, 0x10, 0x08));
            } else {
                rimGrad.setColorAt(0.0, QColor(0xff, 0xd8, 0x4a));
                rimGrad.setColorAt(0.35, QColor(0xc8, 0x82, 0x18));
                rimGrad.setColorAt(1.0, QColor(0x4a, 0x2c, 0x05));
            }

            // 按键填充色（默认纯黑；点击短暂变红）
            QBrush fillBrush;
            if (flashed) {
                QLinearGradient redGrad(cell.topLeft(), cell.bottomLeft());
                redGrad.setColorAt(0.0, QColor(0xd9, 0x26, 0x26));
                redGrad.setColorAt(1.0, QColor(0x8a, 0x0c, 0x0c));
                fillBrush = QBrush(redGrad);
            } else if (hovered) {
                fillBrush = QBrush(QColor(0x1b, 0x16, 0x0e));
            } else {
                fillBrush = QBrush(QColor(0x05, 0x04, 0x03));
            }

            painter.setPen(QPen(QBrush(rimGrad), qMax<qreal>(2.0, cell.width() * 0.045)));
            painter.setBrush(fillBrush);
            painter.drawRoundedRect(cell, radius, radius);

            QString ch;
            if (c < words.size() && r < words[c].size())
                ch = words[c].mid(r, 1);

            painter.setPen(flashed ? QColor(0xff, 0xe8, 0xc8)
                                   : QColor(0xeb, 0xa8, 0x2e));
            painter.drawText(cell, Qt::AlignCenter, ch);
        }
    }

    painter.restore();
}

QImage panelImage(const QStringList &words, int flashRow, int flashCol)
{
    QImage img(PanelSize, PanelSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    paintPanel(p, QRectF(0, 0, PanelSize, PanelSize), words, flashRow, flashCol);
    return img;
}
}
