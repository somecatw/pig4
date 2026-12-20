#ifndef BILLARDART_H
#define BILLARDART_H

#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QStringList>

namespace BillardArt
{
inline constexpr int PanelSize = 320;
inline constexpr int PanelHeight = PanelSize + (PanelSize * 142 + 125) / 250;
inline constexpr int GridSize = 4;

// 返回 4×4 按键网格中 (row, col) 格在 panelRect 内的矩形。
QRectF cellRect(int row, int col, const QRectF &panelRect);

// 元件 1503 的滑盖下移 142/250，露出放大镜。
QRectF coverRect(const QRectF &bounds, qreal progress);
QRectF magnifierRect(const QRectF &bounds);

// 绘制台球室 4×4 单词密码面板（纵向排列 4 个 4 字母单词）。
// flashRow/flashCol >= 0 时，对应按键背景显示为红色高亮。
void paintPanel(QPainter &painter, const QRectF &panelRect,
                const QStringList &words, qreal progress, bool taken,
                int flashRow = -1, int flashCol = -1,
                int hoverRow = -1, int hoverCol = -1);

QImage panelImage(const QStringList &words, bool open = false, bool taken = false);
}

#endif // BILLARDART_H
