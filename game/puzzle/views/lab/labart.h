#ifndef LABART_H
#define LABART_H

#include <QImage>
#include <QRect>
#include <QVector>

// 六楼北走廊的八数码华容道：3×3 黑底白线滑块，复位按钮，以及解开后
// 向上滑开露出的刷卡器。绘制和 3D sprite 共用同一套坐标。
namespace LabArt
{
constexpr int PanelSize = 356;

QImage gridPanelImage(const QVector<int> &board);
QImage readerImage();

QRect gridCellRect(int index);
QRect resetRect();
QRect readerHitRect();
} // namespace LabArt

#endif // LABART_H
