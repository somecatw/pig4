#ifndef ITEMICONS_H
#define ITEMICONS_H

#include <QColor>
#include <QImage>
#include <QString>

// 原版 Flash 用库里的矢量/位图元件拼道具图标；这里用 QPainter 生成同样的变体。
// 目前只做占位，等有正式美术资源后可以替换绘制实现，不影响背包数据。
namespace ItemIcons
{
// 指向 assets/images：silver_key.png / key_template.png / remote.png / door_card.png。
// 找不到时回退到纯代码绘制的占位图。
void setImageDirectory(const QString &dir);
QImage imageIcon(const QString &fileName);

QColor silver();
QColor bronze();
QColor gold();

// number > 0 时用 key_template.png 并在钥匙头叠数字，用于 1~9 号钥匙。
QImage keyIcon(const QColor &metal, int number = 0);
QImage moonBlockIcon();
// 金币：优先用 assets/images/coin.png，缺图时程序绘制占位。
QImage coinIcon();

// 日记本封面/开本中帧是灰色画框，统一染成和摊开书体一致的深绿色。
QImage diaryCoverIcon();
QImage diaryOpeningIcon();
// 宝箱正面盖一个金币形状的圆形凹槽（用金币解锁的宝箱）。
QImage chestCoinSlotIcon(bool open);
QImage triangleShardIcon(const QColor &color, int variant);
// 月亮碎片：同一套直角三角形（20°）、均一填充色，无渐变/高光。
QImage pinkShardIcon();
QImage blueShardIcon();       // #0000ff
QImage orangeShardIcon();     // #ff6600
QImage cyanShardIcon();       // #00ffff
QImage colorfulShardIcon();
}

#endif // ITEMICONS_H
