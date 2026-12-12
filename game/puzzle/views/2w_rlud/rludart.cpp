#include "rludart.h"
#include "itemicons.h"

#include <QFont>
#include <QPen>

namespace RludArt
{
namespace
{
constexpr int CompartmentWidth = 300;
constexpr int CompartmentHeight = 260;
constexpr int BoardMarginX = 20;
constexpr int UnsolvedBoardTop = 110;
constexpr int BoardHeight = 400;
constexpr int BatteryBoxWidth = 60;
constexpr int BatteryBoxHeight = 80;

QColor magentaColor()
{
    return QColor(0xff, 0x00, 0xff);
}

QColor cyanColor()
{
    return QColor(0x00, 0xff, 0xff);
}

QColor clueColor()
{
    return QColor(0x33, 0xff, 0x66);
}

const QImage &batteryIcon()
{
    static const QImage image =
        ItemIcons::imageIcon(QStringLiteral("battery1.png"));
    return image;
}

void paintCompartment(QPainter &painter, bool batteryTaken, bool hoverBattery)
{
    const QRectF c = compartmentRect();
    // 参考图里的暗格是纯黑开口，外面没有木板边框；边框属于下方的 RLUD 板。
    painter.fillRect(c, QColor(0x02, 0x02, 0x02));

    QFont font(QStringLiteral("Consolas"));
    font.setBold(true);
    font.setPixelSize(28);
    painter.setFont(font);
    painter.setPen(clueColor());
    painter.drawText(QRectF(c.left(), c.top() + c.height() * 0.12,
                            c.width(), 30),
                     Qt::AlignCenter, QStringLiteral("$= 4,3,1 =$"));
    painter.drawText(QRectF(c.left(), c.top() + c.height() * 0.32,
                            c.width(), 30),
                     Qt::AlignCenter, QStringLiteral("-0↓↓↓↓0-"));
    // 第三行是 |，位置正好在干电池后面；没取走电池时被电池挡住。
    painter.drawText(QRectF(c.left(), c.top() + c.height() * 0.58,
                            c.width(), 30),
                     Qt::AlignCenter, QStringLiteral("|"));

    if (!batteryTaken) {
        const QRectF box = batteryRect();
        const QImage &icon = batteryIcon();
        if (!icon.isNull()) {
            // 图标是带透明边距的方形图；按参考图拉成细长电池。
            painter.drawImage(box, icon);
        } else {
            // 电池图标加载失败时的简单占位。
            const QRectF body(box.center().x() - box.width() * 0.22,
                              box.top() + box.height() * 0.08,
                              box.width() * 0.44, box.height() * 0.78);
            painter.fillRect(body, QColor(0x2a, 0x2a, 0x2a));
            painter.setPen(QPen(QColor(0xc8, 0x7a, 0x2a), 4));
            painter.drawLine(QPointF(body.center().x(), body.top() - 4),
                             QPointF(body.center().x(), body.top() + 4));
        }

        if (hoverBattery) {
            painter.setPen(QPen(clueColor().lighter(130), 2.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(box.adjusted(-5, -5, 5, 5));
        }
    }

    // 第四行是 ——，在电池下方，始终可见。
    painter.setPen(clueColor());
    painter.drawText(QRectF(c.left(), c.top() + c.height() * 0.86,
                            c.width(), 30),
                     Qt::AlignCenter, QStringLiteral("——"));
}

void paintBoard(QPainter &painter, const QRectF &board,
                const QVector<int> &digits, const Groups &groups,
                int hoverDigit)
{
    painter.fillRect(board, QColor(0x5c, 0x43, 0x2d));
    painter.fillRect(board.adjusted(6, 6, -6, -6), QColor(0x02, 0x02, 0x02));
    painter.setPen(QPen(QColor(0x8a, 0x6a, 0x4a), 2.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(board.adjusted(1.5, 1.5, -1.5, -1.5));

    const QRectF inner = board.adjusted(18, 16, -18, -14);
    const qreal digitTop = board.bottom() - 14 - 64;
    const qreal rowsTop = inner.top();
    const qreal rowsHeight = digitTop - rowsTop - 10;
    const qreal rowH = rowsHeight / Rows;

    // 四组之间留出明显更大的间距，组内三个格子紧凑排列。
    const qreal groupGap = inner.width() * 0.032;
    const qreal tokenGap = inner.width() * 0.006;
    const qreal groupWidth =
        (inner.width() - (Columns - 1) * groupGap) / Columns;
    const qreal tokenW = (groupWidth - (GroupColumns - 1) * tokenGap)
                       / GroupColumns;

    QFont tokenFont(QStringLiteral("Consolas"));
    tokenFont.setBold(true);
    tokenFont.setPixelSize(qMax(14, int(tokenW * 0.6)));
    painter.setFont(tokenFont);

    for (int row = 0; row < Rows; ++row) {
        for (int groupIndex = 0; groupIndex < Columns; ++groupIndex) {
            if (groupIndex >= groups.size())
                continue;
            const Group &group = groups.at(groupIndex);
            const qreal groupX = inner.left()
                + groupIndex * (groupWidth + groupGap);
            const qreal y = rowsTop + row * rowH;
            for (int col = 0; col < GroupColumns; ++col) {
                const int cell = row * GroupColumns + col;
                const QString move = group.moves.value(cell);
                if (move.isEmpty())
                    continue;
                painter.setPen(group.starts.contains(cell) ? magentaColor()
                                                          : cyanColor());
                const QRectF tokenRect(groupX + col * (tokenW + tokenGap),
                                       y, tokenW, rowH);
                painter.drawText(tokenRect, Qt::AlignLeft | Qt::AlignVCenter,
                                 move);
            }
        }
    }

    QFont digitFont(QStringLiteral("Consolas"));
    digitFont.setBold(true);
    digitFont.setPixelSize(30);
    painter.setFont(digitFont);

    for (int i = 0; i < DigitCount; ++i) {
        const QRectF r = digitRect(i, board);
        const bool hovered = (i == hoverDigit);
        painter.fillRect(r, QColor(0x01, 0x01, 0x01));
        painter.setPen(QPen(hovered ? clueColor() : QColor(0x6b, 0x4a, 0x2e),
                            hovered ? 2.5 : 2.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
        painter.setPen(QColor(0xf4, 0xf4, 0xf4));
        painter.drawText(r, Qt::AlignCenter,
                         QString::number(digits.value(i, 0)));
    }
}
} // namespace

QRectF compartmentRect()
{
    return QRectF((CanvasWidth - CompartmentWidth) * 0.5, UnsolvedBoardTop,
                  CompartmentWidth, CompartmentHeight);
}

QRectF boardRect(qreal slide)
{
    return QRectF(BoardMarginX,
                  UnsolvedBoardTop + CompartmentHeight * qBound(0.0, slide, 1.0),
                  CanvasWidth - BoardMarginX * 2, BoardHeight);
}

QRectF digitRect(int index, const QRectF &board)
{
    constexpr qreal boxW = 58.0;
    constexpr qreal boxH = 64.0;
    constexpr qreal gap = 80.0;
    const qreal total = DigitCount * boxW + (DigitCount - 1) * gap;
    const qreal x0 = board.center().x() - total * 0.5;
    const qreal y = board.bottom() - 14.0 - boxH;
    return QRectF(x0 + index * (boxW + gap), y, boxW, boxH);
}

QRectF batteryRect()
{
    const QRectF c = compartmentRect();
    return QRectF(c.center().x() - BatteryBoxWidth * 0.5,
                  c.top() + c.height() * 0.52,
                  BatteryBoxWidth, BatteryBoxHeight);
}

void paint(QPainter &painter, const QRectF &canvas,
           const QVector<int> &digits, const Groups &groups, qreal slide,
           bool solved, bool batteryTaken,
           int hoverDigit, bool hoverBattery)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    // 画布本身透明：3D sprite 只显示实际板面和暗格，不出现预留空间的黑边。
    Q_UNUSED(canvas);

    if (solved)
        paintCompartment(painter, batteryTaken, hoverBattery);

    paintBoard(painter, boardRect(slide), digits, groups, hoverDigit);

    painter.restore();
}

QImage panelImage(const QVector<int> &digits, const Groups &groups,
                  qreal slide, bool solved, bool batteryTaken)
{
    QImage image(CanvasWidth, CanvasHeight, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    paint(painter, QRectF(0, 0, CanvasWidth, CanvasHeight),
          digits, groups, slide, solved, batteryTaken);
    return image;
}
}
