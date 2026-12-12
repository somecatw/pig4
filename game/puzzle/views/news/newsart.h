#ifndef NEWSART_H
#define NEWSART_H

#include <QImage>
#include <QPointF>
#include <QVector>

// 5F 北走廊齿轮机关（news）：8 个螺栓、N 随机朝向。
// 正确顺序是 N -> E -> W -> S（索引 +0, +2, +6, +4，顺时针）。
namespace News {

constexpr int CanvasWidth = 520;
constexpr int CanvasHeight = 520;
constexpr int BoltCount = 8;

QPointF boltCenter(int index);
// 返回命中的螺栓索引，未命中 -1。
int boltAt(const QPointF &pos);

// northIndex: N 所在螺栓；pressed: 已按下的螺栓；solved: 齿轮变灰。
QImage panelImage(int northIndex, bool solved, const QVector<int> &pressed = {});

// 正确按压顺序（N, E, W, S）。
QVector<int> solutionOrder(int northIndex);

} // namespace News

#endif // NEWSART_H
