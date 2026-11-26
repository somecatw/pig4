#include "chessart.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>

namespace {

constexpr int PlayerMark = 1;
constexpr int AiMark = 2;
constexpr int BoardPixels = 384;

QColor grimeColor(int value)
{
    static const QColor colors[] = {
        QColor(36, 31, 26, 22),
        QColor(112, 102, 88, 16),
        QColor(64, 58, 48, 20),
        QColor(145, 136, 116, 12),
    };
    return colors[value % 4];
}

void drawPlayerMark(QPainter &painter, const QRectF &cell)
{
    const qreal side = qMin(cell.width(), cell.height());
    QRectF mark(cell.center().x() - side * 0.28,
                cell.center().y() - side * 0.28,
                side * 0.56, side * 0.56);

    // 玩家执 X，参考图里的红色叉。
    painter.setBrush(Qt::NoBrush);
    const QPointF a(mark.left(), mark.top());
    const QPointF b(mark.right(), mark.top());
    const QPointF c(mark.left(), mark.bottom());
    const QPointF d(mark.right(), mark.bottom());

    painter.setPen(QPen(QColor(255, 38, 30, 45), side * 0.16,
                        Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(a, d);
    painter.drawLine(b, c);
    painter.setPen(QPen(QColor(255, 38, 30, 90), side * 0.10,
                        Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(a, d);
    painter.drawLine(b, c);
    painter.setPen(QPen(QColor(255, 44, 34), side * 0.062,
                        Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(a, d);
    painter.drawLine(b, c);
}

void drawAiMark(QPainter &painter, const QRectF &cell)
{
    const qreal side = qMin(cell.width(), cell.height());
    QRectF mark(cell.center().x() - side * 0.28,
                cell.center().y() - side * 0.28,
                side * 0.56, side * 0.56);

    // 机关执 O，参考图里的绿色圆环。
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(36, 255, 40, 48), side * 0.15,
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawEllipse(mark.adjusted(-side * 0.035, -side * 0.035,
                                      side * 0.035, side * 0.035));
    painter.setPen(QPen(QColor(48, 255, 48, 90), side * 0.10,
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawEllipse(mark);
    painter.setPen(QPen(QColor(45, 255, 42), side * 0.055,
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawEllipse(mark);
}

void drawCell(QPainter &painter, const QRectF &rect, int mark)
{
    // 深色内凹格，外面有一圈偏白的金属边。
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 125));
    painter.drawRect(rect.translated(2.0, 3.0));

    QLinearGradient glass(rect.topLeft(), rect.bottomRight());
    glass.setColorAt(0.0, QColor(12, 12, 11));
    glass.setColorAt(0.55, QColor(5, 5, 5));
    glass.setColorAt(1.0, QColor(20, 18, 15));
    painter.setBrush(glass);
    painter.setPen(QPen(QColor(210, 205, 188, 190), 1.7));
    painter.drawRect(rect);

    painter.setPen(QPen(QColor(0, 0, 0, 130), 1.0));
    painter.drawRect(rect.adjusted(3, 3, -3, -3));

    if (mark == PlayerMark)
        drawPlayerMark(painter, rect);
    else if (mark == AiMark)
        drawAiMark(painter, rect);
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

    const qreal side = qMin(boardSize.width(), boardSize.height());
    const qreal margin = side * 0.045;
    const qreal gap = side * 0.03;
    const qreal cell = (side - margin * 2.0 - gap * 2.0) / 3.0;
    const int row = index / 3;
    const int col = index % 3;
    return QRectF(margin + col * (cell + gap),
                  margin + row * (cell + gap), cell, cell);
}

QImage chessBoardImage(const QVector<int> &board)
{
    const QSize size = chessBoardSize();
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF frame(0.5, 0.5, size.width() - 1.0, size.height() - 1.0);

    // 旧金属外框。
    QLinearGradient metal(0, 0, size.width(), size.height());
    metal.setColorAt(0.00, QColor(123, 117, 105));
    metal.setColorAt(0.18, QColor(82, 78, 70));
    metal.setColorAt(0.50, QColor(57, 54, 49));
    metal.setColorAt(0.78, QColor(91, 83, 70));
    metal.setColorAt(1.00, QColor(63, 58, 50));
    painter.fillRect(frame, metal);

    // 固定种子的锈斑/划痕，保证 2D 和 3D 画面一致。
    QRandomGenerator rng(0x51a7c3u);
    painter.save();
    painter.setClipRect(frame);
    for (int i = 0; i < 240; ++i) {
        const qreal x = rng.bounded(size.width());
        const qreal y = rng.bounded(size.height());
        const qreal r = 1.0 + rng.bounded(110) / 10.0;
        painter.setPen(Qt::NoPen);
        painter.setBrush(grimeColor(i));
        painter.drawEllipse(QPointF(x, y), r, r * 0.65);
    }
    for (int i = 0; i < 46; ++i) {
        const qreal x = rng.bounded(size.width());
        const qreal y = rng.bounded(size.height());
        const qreal dx = qreal(rng.bounded(90)) - 45.0;
        const qreal dy = qreal(rng.bounded(30)) - 15.0;
        painter.setPen(QPen(QColor(190, 181, 160, 18), 1.0));
        painter.drawLine(QPointF(x, y), QPointF(x + dx, y + dy));
    }
    painter.restore();

    // 外框高低边。
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(28, 25, 21, 220), 2.0));
    painter.drawRect(frame.adjusted(1, 1, -1, -1));
    painter.setPen(QPen(QColor(220, 211, 190, 60), 1.0));
    painter.drawLine(frame.topLeft() + QPointF(4, 3),
                     frame.topRight() + QPointF(-4, 3));
    painter.setPen(QPen(QColor(0, 0, 0, 95), 1.0));
    painter.drawLine(frame.bottomLeft() + QPointF(4, -3),
                     frame.bottomRight() + QPointF(-4, -3));

    // 内凹的棋盘底板。
    const QRectF inner = frame.adjusted(12, 12, -12, -12);
    painter.setPen(QPen(QColor(31, 28, 24, 200), 2.0));
    painter.setBrush(QColor(14, 13, 12));
    painter.drawRect(inner);
    painter.setPen(QPen(QColor(160, 153, 135, 45), 1.0));
    painter.drawRect(inner.adjusted(2, 2, -2, -2));

    // 四角的螺钉。
    painter.setPen(QPen(QColor(20, 18, 15, 180), 1.0));
    painter.setBrush(QColor(78, 72, 61));
    for (const QPointF &corner : {
             QPointF(11, 11), QPointF(size.width() - 11, 11),
             QPointF(11, size.height() - 11),
             QPointF(size.width() - 11, size.height() - 11)}) {
        painter.drawEllipse(corner, 3.0, 3.0);
        painter.drawLine(corner + QPointF(-2, 0), corner + QPointF(2, 0));
    }

    const QSizeF boardSize(size);
    for (int i = 0; i < 9; ++i) {
        const int mark = board.size() > i ? board.at(i) : 0;
        drawCell(painter, chessCellRect(i, boardSize), mark);
    }

    painter.setPen(QPen(QColor(0, 0, 0, 170), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(frame.adjusted(4, 4, -4, -4));

    return img;
}
