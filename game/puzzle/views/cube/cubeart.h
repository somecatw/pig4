#ifndef CUBEART_H
#define CUBEART_H

#include <QImage>
#include <QRectF>
#include <QSize>
#include <QVector>

// 动力室转动魔方机关的程序化外观。画布宽高比与机关背后的显示器一致
// （12.22 × 8.91 源单位），界面 1 是三楼平面九宫格（中心那格是手），
// 界面 2/3 是魔方控制系统。图标取自 assets/images：hand_icon.png、
// cube1.png（灰魔方）、cube2.png（红带魔方）。
namespace CubeArt
{
// 八个按键按阅读顺序编号，中间那格固定是手，不参与编号。
constexpr int ButtonCount = 8;

QSize canvasSize();
// 界面 1：pressed 长度不足 8 时按未按下处理。
QImage gridImage(const QVector<bool> &pressed);
QRectF cellRect(int button, const QSizeF &canvasSize);
// 界面 2/3：rotated 为 true 时画红带魔方和“魔方复位”。
QImage panelImage(bool rotated);
QRectF okRect(const QSizeF &canvasSize);
} // namespace CubeArt

#endif // CUBEART_H
