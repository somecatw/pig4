#ifndef COLORBOARDART_H
#define COLORBOARDART_H

#include <QColor>
#include <QImage>
#include <QList>
#include <QSize>

class QPainter;
class QRectF;

namespace ColorBoardArt
{

constexpr int DigitCount = 10;

// 10 种固定候选颜色：纯 R/G/B、品红、黄、青、白、#ff9900、#9900ff、#666666。
QList<QColor> palette();

// 默认颜色映射（索引 0..9 对应数字 0..9 的颜色，与参考图一致）。
QList<QColor> defaultDigitColors();

// 默认 10 个格位上的数字排布（中列 8,1,2,6 / 左列 7,3,5 / 右列 4,0,9）。
QList<int> defaultSlotDigits();

// 在指定矩形内绘制整块提示板（木框 + 黑底 + 3 列 10 个符号）。
void paintBoard(QPainter &painter, const QRectF &rect,
                const QList<QColor> &digitColors,
                const QList<int> &slotDigits = {});

// 生成用于 3D 世界 sprite 或预览的离线图片。
QImage panelImage(const QList<QColor> &digitColors,
                  const QList<int> &slotDigits = {},
                  const QSize &size = QSize(512, 512));

} // namespace ColorBoardArt

#endif // COLORBOARDART_H
