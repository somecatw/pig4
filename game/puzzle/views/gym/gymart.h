#ifndef GYMART_H
#define GYMART_H

#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QVector>

namespace GymArt
{
inline constexpr int PanelSize = 420;
inline constexpr int GridSize = 3;

bool isEditableCell(int index);
QRectF cellRect(int index, const QRectF &panelRect);

void paintPanel(QPainter &painter, const QRectF &panelRect,
                const QVector<int> &board, int hoverIndex = -1);

QImage panelImage(const QVector<int> &board);
}

#endif // GYMART_H
