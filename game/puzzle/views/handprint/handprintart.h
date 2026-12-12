#ifndef HANDPRINTART_H
#define HANDPRINTART_H

#include <QImage>

// 三楼外圈的血手印线索。assets/images/hand.png 是红色手印；原作里走廊
// （西/东/北）的手印是白色，这里按明暗把红色压成灰白，保留手印的纹理。
namespace HandprintArt
{
// 缺图时返回空图，sprite 会按约定隐藏。
QImage handImage(bool white);
}

#endif // HANDPRINTART_H
