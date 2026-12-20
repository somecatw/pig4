#include "billardart.h"
#include "itemicons.h"

#include <QFont>
#include <QLinearGradient>
#include <QPen>

namespace BillardArt
{
QRectF cellRect(int row, int col, const QRectF &panelRect)
{
    // 元件 1502 的四列按纵向读，按钮原始尺寸 50×50，整组缩放到 95%。
    constexpr qreal rows[] = {0, 58, 116, 173};
    const qreal scale = panelRect.width() / 250.;
    return {panelRect.left() + scale * (30.05 + 47.5 * col),
            panelRect.top() + scale * (21.65 + 0.95 * rows[row]),
            47.5 * scale, 47.5 * scale};
}

QRectF coverRect(const QRectF &bounds, qreal progress)
{
    const qreal side = bounds.width();
    return {bounds.left(), bounds.top() + progress * (bounds.height() - side), side, side};
}

QRectF magnifierRect(const QRectF &bounds)
{
    const qreal scale = bounds.width() / 250.;
    return {bounds.left() + 85.9 * scale, bounds.top() + 12 * scale,
            72 * scale, 112 * scale};
}

void paintPanel(QPainter &painter, const QRectF &bounds,
                const QStringList &words, qreal progress, bool taken,
                int flashRow, int flashCol,
                int hoverRow, int hoverCol)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto panelRect = coverRect(bounds, progress);
    if (progress > 0) {
        const QRectF recess(panelRect.left(), bounds.top(), panelRect.width(), panelRect.width());
        painter.fillRect(recess, QColor(51, 51, 51));
        painter.setPen(QPen(QColor(255, 153, 51), 3));
        painter.drawLine(recess.topLeft(), recess.topRight());
        painter.drawLine(recess.topLeft(), recess.bottomLeft());
        if (!taken) {
            static const QImage lens = ItemIcons::imageIcon("magnifier.png");
            painter.drawImage(magnifierRect(bounds), lens);
        }
    }

    // 原作 820 和九巧板共用 Bitmap 819，m9 将绿色通道减半、蓝色清零。
    static const QImage metal = [] {
        QImage img = ItemIcons::imageIcon("jiuqiao_metal.jpg").convertToFormat(QImage::Format_RGB32);
        QPainter tint(&img);
        tint.setCompositionMode(QPainter::CompositionMode_Multiply);
        tint.fillRect(img.rect(), QColor(255, 128, 0));
        tint.end();
        return img;
    }();
    painter.drawImage(panelRect, metal);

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

QImage panelImage(const QStringList &words, bool open, bool taken)
{
    QImage img(PanelSize, PanelHeight, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    paintPanel(p, img.rect(), words, open ? 1. : 0., taken);
    return img;
}
}
