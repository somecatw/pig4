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
QImage triangleShardIcon(const QColor &color, int variant);
// 月亮碎片：同一套直角三角形（20°）、均一填充色，无渐变/高光。
QImage pinkShardIcon();
QImage blueShardIcon();       // #0000ff
QImage orangeShardIcon();     // #ff6600
QImage cyanShardIcon();       // #00ffff
QImage colorfulShardIcon();

// pickup 配置里的 icon 字段解析，世界 sprite 和背包图标共用：
//   "key:3"          -> 数字钥匙图标
//   "shard:blue"     -> 统一碎片图标（pink / blue / orange / cyan）
//   "paper_fold.png" -> assets/images 下的图片
// icon 为空时回退到 assets/images/<itemId>.png。
QImage pickupIcon(const QString &icon, const QString &itemId = QString());

// 按道具 id 推导默认图标和显示名（如 key_3 -> 3号钥匙、shard_pink -> 粉色碎片）。
QImage iconForItemId(const QString &itemId);
QString nameForItemId(const QString &itemId);
}

#endif // ITEMICONS_H
