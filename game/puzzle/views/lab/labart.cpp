#include "labart.h"

#include <QFont>
#include <QPainter>
#include <QPen>

namespace {

constexpr int kGridX = 43;
constexpr int kGridY = 20;
constexpr int kCell = 90;
constexpr int kGridSize = kCell * 3;
const QRect kResetRect(103, 312, 150, 40);
const QRect kReaderRect(104, 70, 148, 216);

const QColor kGridBackground(0x00, 0x00, 0x00);
const QColor kGridLine(0x35, 0x35, 0x35);
const QColor kBlank(0x66, 0x66, 0x66);
const QColor kWhite(0xf2, 0xf2, 0xf2);
const QColor kPanelBorder(0x3a, 0x3a, 0x3a);

// 每个 tile 是“正方形回路”被 3×3 切开后的一块。坐标相对 cell：
// 左线 41、右线 58、上线 38、下线 54；空位是圆心灰块。
void drawTileSegments(QPainter &p, const QRect &cell, int tile)
{
    const int left = cell.left() + 41;
    const int right = cell.left() + 58;
    const int top = cell.top() + 38;
    const int bottom = cell.top() + 54;
    const int x0 = cell.left();
    const int x1 = cell.right() + 1;
    const int y0 = cell.top();
    const int y1 = cell.bottom() + 1;

    p.setPen(QPen(kWhite, 4, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    switch (tile) {
    case 1: // 左上角
        p.drawLine(left, top, x1, top);
        p.drawLine(left, top, left, y1);
        break;
    case 2: // 上边
        p.drawLine(x0, top, x1, top);
        break;
    case 3: // 右上角
        p.drawLine(x0, top, right, top);
        p.drawLine(right, top, right, y1);
        break;
    case 4: // 左边
        p.drawLine(left, y0, left, y1);
        break;
    case 5: // 右边
        p.drawLine(right, y0, right, y1);
        break;
    case 6: // 左下角
        p.drawLine(left, y0, left, bottom);
        p.drawLine(left, bottom, x1, bottom);
        break;
    case 7: // 下边
        p.drawLine(x0, bottom, x1, bottom);
        break;
    case 8: // 右下角
        p.drawLine(right, y0, right, bottom);
        p.drawLine(x0, bottom, right, bottom);
        break;
    default:
        break;
    }
}

} // namespace

namespace LabArt {

QRect gridCellRect(int index)
{
    if (index < 0 || index >= 9)
        return {};
    return QRect(kGridX + (index % 3) * kCell,
                 kGridY + (index / 3) * kCell,
                 kCell, kCell);
}

QRect resetRect()
{
    return kResetRect;
}

QRect readerHitRect()
{
    return kReaderRect;
}

QImage gridPanelImage(const QVector<int> &board)
{
    QImage img(PanelSize, PanelSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(0x1b, 0x1b, 0x1b));

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(QRect(0, 0, PanelSize, PanelSize), kGridBackground);
    p.setPen(QPen(kPanelBorder, 2));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(1, 1, PanelSize - 2, PanelSize - 2));

    // 细网格线，让黑底 tile 的边界可见。
    p.setPen(QPen(kGridLine, 1));
    for (int i = 1; i < 3; ++i) {
        p.drawLine(kGridX + i * kCell, kGridY,
                   kGridX + i * kCell, kGridY + kGridSize);
        p.drawLine(kGridX, kGridY + i * kCell,
                   kGridX + kGridSize, kGridY + i * kCell);
    }

    for (int i = 0; i < 9; ++i) {
        const QRect cell = gridCellRect(i);
        const int tile = i < board.size() ? board.at(i) : 0;
        p.fillRect(cell, tile == 0 ? kBlank : kGridBackground);
        if (tile != 0)
            drawTileSegments(p, cell, tile);
    }

    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(0x44, 0x44, 0x44), 2));
    p.setBrush(QColor(0x08, 0x08, 0x08));
    p.drawRect(kResetRect);
    QFont font(QStringLiteral("Arial"));
    font.setPixelSize(20);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    p.setPen(QColor(0x9a, 0x9a, 0x9a));
    p.drawText(kResetRect, Qt::AlignCenter, QStringLiteral("RESET"));

    return img;
}

QImage readerImage()
{
    QImage img(PanelSize, PanelSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(0x4b, 0x40, 0x37));

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(0x2a, 0x24, 0x20), 2));
    p.setBrush(QColor(0x3a, 0x35, 0x31));
    p.drawRoundedRect(kReaderRect, 16, 16);

    const QRect inner = kReaderRect.adjusted(18, 18, -18, -18);
    p.setPen(QPen(QColor(0x55, 0x55, 0x55), 2));
    p.setBrush(QColor(0x08, 0x08, 0x08));
    p.drawRoundedRect(inner, 12, 12);

    // 简化的 RFID 图标：卡片、手掌和射频弧线。
    p.setPen(QPen(QColor(0xf0, 0xf0, 0xf0), 4,
                  Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const QPointF center(inner.center().x(), inner.center().y() + 22);
    p.drawEllipse(center, 7, 7);
    for (int i = 1; i <= 3; ++i) {
        const qreal r = 24.0 + i * 18.0;
        p.drawArc(QRectF(center.x() - r, center.y() - r, r * 2, r * 2),
                  130 * 16, 100 * 16);
        p.drawArc(QRectF(center.x() - r, center.y() - r, r * 2, r * 2),
                  -50 * 16, 100 * 16);
    }

    p.setPen(QPen(QColor(0xf0, 0xf0, 0xf0), 3,
                  Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const QRectF card(inner.left() + 18, inner.top() + 18, 38, 56);
    p.drawRoundedRect(card, 4, 4);
    p.drawLine(card.topRight(), card.topRight() + QPointF(18, -12));
    p.drawLine(card.bottomRight(), card.bottomRight() + QPointF(18, 16));
    p.drawLine(card.topRight() + QPointF(18, -12),
               card.bottomRight() + QPointF(18, 16));

    p.setPen(QPen(QColor(0x25, 0x68, 0xe8), 7,
                  Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(kReaderRect.left() + 6, kReaderRect.top() + 5, 80, 80),
              115 * 16, 95 * 16);
    p.drawArc(QRectF(kReaderRect.right() - 86, kReaderRect.bottom() - 85, 80, 80),
              -65 * 16, 95 * 16);

    return img;
}

} // namespace LabArt
