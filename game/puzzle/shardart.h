#ifndef SHARDART_H
#define SHARDART_H

#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QRectF>

class QPainter;

// 月亮碎片的背包图标和机关贴图共用几何和颜色。
namespace ShardArt
{
inline constexpr qreal PinkAngleDegrees = 20.0;

// 碎片填充色。轮廓和形状与粉色碎片完全一致。
const QColor &pinkColor();
const QColor &blueColor();
const QColor &orangeColor();
const QColor &cyanColor();
const QColor &greenColor();
void drawGreenShard(QPainter &p, const QRectF &box);
void drawSkyBlueShard(QPainter &p, const QRectF &box);
QImage redIcon();
QImage yellowIcon();
QImage greenIcon();
QImage purpleIcon();
QImage skyBlueIcon();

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
