#ifndef ELECTROART_H
#define ELECTROART_H

#include <QImage>
#include <QString>

// 405 放电机关面板与更衣室线索共用的 2D 外观。
// 两块都是 4:3，世界 sprite 和全屏视图共用同一张图。
namespace ElectroArt {

// 面板与线索共用 3:2 画布；背景 elec1 拉伸铺满，灯 54x54
// （elec2 绿 = 1，elec3 红 = 0）。
constexpr int CanvasWidth = 450;
constexpr int CanvasHeight = 300;

// bits 的 bit0 是左上，行优先 2x4。1 亮绿灯，0 亮红灯。
QImage panelImage(int bits);

// 透明背景的 2x4 六边形线索：黑色描边，1 填黑、0 不填充。
// pattern 为空时返回全透明图（密码还没生成）。
QImage clueImage(const QString &pattern);

int lightCenterX(int column);
int lightCenterY(int row);

} // namespace ElectroArt

#endif // ELECTROART_H
