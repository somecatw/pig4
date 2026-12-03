#ifndef SHARDART_H
#define SHARDART_H

#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QRectF>

// 月亮碎片的统一外观：原版里碎片是同一套均一颜色，靠形状区分。
// 所有碎片共用同一个直角三角形（顶角约 20°，竖直放置，斜边在右），
// 颜色区分粉色、蓝色(#0000ff)、橙色(#ff6600)、青色(#00ffff)。
// 后续九碎片机关可以在这里注册更多颜色，并复用同一套图标/面板绘制。
namespace ShardArt
{
inline constexpr qreal PinkAngleDegrees = 20.0;

// 碎片填充色。轮廓和形状与粉色碎片完全一致。
const QColor &pinkColor();
const QColor &blueColor();
const QColor &orangeColor();
const QColor &cyanColor();

// 面板坐标里的三角包围盒；pinkPath() 会在盒子里按 20° 计算实际宽高。
QRectF pinkPanelTriangleBox(qreal panelSize);
QPainterPath pinkPath(const QRectF &box);

// 背包图标：透明底、均一填充色、深色描边，无渐变/高光。
QImage shardIcon(const QColor &color, int size = 256);
QImage pinkIcon(int size = 256);

// 粉色槽的 2D 面板；2D 操作界面和 3D sprite 共用同一张图。
QImage pinkPanelImage(bool filled, int size = 356);
}

#endif // SHARDART_H
