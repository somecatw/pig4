#ifndef STUDYART_H
#define STUDYART_H

#include <QImage>
#include <QPainterPath>
#include <QRect>
#include <QStringList>
#include <QVector>

namespace StudyArt
{
inline constexpr int PanelSize = 420;
inline constexpr int SlotCount = 4;
inline constexpr int DigitCount = 8;

QRect recessRect();
// 四个直角三角形槽位（从左到右 0..3）：
//   0: 左下三角, 1: 左上三角, 2: 右上三角, 3: 右下三角
QPainterPath slotPath(int slot);
QRect digitRect(int index);
QRect confirmButtonRect();

QImage panelImage(const QStringList &slots4, const QVector<int> &digits,
                  bool confirmPressed = false);
}

#endif // STUDYART_H
