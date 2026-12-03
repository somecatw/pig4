#ifndef POOLART_H
#define POOLART_H

#include <QImage>
#include <QRect>

// 游泳池密码器的程序化外观。面板尺寸固定，2D 操作界面和 3D sprite
// 使用同一张图，因此按键坐标也在这里统一给出。
namespace PoolArt
{
constexpr int PanelSize = 356;

QImage keypadImage();
// 密码正确后向左滑开的柜内画面；cardPresent=false 用于卡片已被取走的状态。
QImage openImage(bool cardPresent);

// 3×3 按键的点击区域（相对面板左上角）。
QRect keyRect(int index);
} // namespace PoolArt

#endif // POOLART_H
