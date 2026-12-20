#ifndef POOLART_H
#define POOLART_H

#include <QImage>

namespace PoolArt
{

QImage keypadImage();
// 密码正确后向左滑开的柜内画面；cardPresent=false 用于卡片已被取走的状态。
QImage openImage(bool cardPresent, bool hidden);
} // namespace PoolArt

#endif // POOLART_H
