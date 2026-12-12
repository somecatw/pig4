#ifndef RLUDART_H
#define RLUDART_H

#include <QColor>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QRectF>
#include <QVector>

// 二楼西走廊的 RLUD 板：四组 3×5 指令网格，每组编码密码的一位。
// 解开后整块板下滑，露出上方暗格里的线索和“干电池”。
namespace RludArt
{
inline constexpr int CanvasWidth = 640;
inline constexpr int CanvasHeight = 800;
inline constexpr int Columns = 4;   // 四组
inline constexpr int Rows = 5;      // 每组 3×5
inline constexpr int GroupColumns = 3;
inline constexpr int CellCount = Rows * GroupColumns;
inline constexpr int DigitCount = 4;

struct Group
{
    // 行优先的 15 个指令，例如 "1R" / "2D"。
    QVector<QString> moves;
    // 紫色起点（0..14），可以不止一个。
    QVector<int> starts;
};
using Groups = QVector<Group>;

QRectF compartmentRect();
// slide: 0 = 未解开，1 = 完全下滑。
QRectF boardRect(qreal slide);
QRectF digitRect(int index, const QRectF &board);
QRectF batteryRect();

void paint(QPainter &painter, const QRectF &canvas,
           const QVector<int> &digits, const Groups &groups, qreal slide,
           bool solved, bool batteryTaken,
           int hoverDigit = -1, bool hoverBattery = false);

QImage panelImage(const QVector<int> &digits, const Groups &groups,
                  qreal slide, bool solved, bool batteryTaken);
}

#endif // RLUDART_H
