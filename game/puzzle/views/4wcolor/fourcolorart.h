#ifndef FOURCOLORART_H
#define FOURCOLORART_H

#include <QColor>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QRectF>
#include <QVector>

// 四楼西走廊颜色幻方面板：几何与健身房幻方一致，但格子内容是
// 6wcolor 定义的“数字 -> 颜色”映射，不显示数字。
namespace FourColorArt
{
inline constexpr int PanelSize = 420;
inline constexpr int GridSize = 3;
inline constexpr int CellCount = GridSize * GridSize;

// 与 GymArt 相同的可编辑格：2/3/5/6，其余五格固定。
bool isEditableCell(int index);
QRectF cellRect(int index, const QRectF &panelRect);

void paintPanel(QPainter &painter, const QRectF &panelRect,
                const QVector<int> &board, const QList<QColor> &digitColors,
                int hoverIndex = -1);

QImage panelImage(const QVector<int> &board, const QList<QColor> &digitColors);
}

#endif // FOURCOLORART_H
