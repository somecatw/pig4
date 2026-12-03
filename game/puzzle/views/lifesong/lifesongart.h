#ifndef LIFESONGART_H
#define LIFESONGART_H

#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QRect>
#include <QString>
#include <QVector>

// 五楼生命之歌机关：上方矩形凹槽分成两个三角槽，下面四位可点击数字。
namespace LifesongArt
{
constexpr int PanelSize = 356;

QImage panelImage(const QString &topShard, const QString &bottomShard,
                  const QVector<int> &digits);

QPainterPath topSlotPath();
QPainterPath bottomSlotPath();
QRect digitRect(int index);

QColor shardColor(const QString &itemId);
} // namespace LifesongArt

#endif // LIFESONGART_H
