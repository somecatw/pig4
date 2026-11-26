#ifndef CHESSART_H
#define CHESSART_H

#include <QImage>
#include <QRectF>
#include <QSize>
#include <QVector>

// 1E 走廊井字棋机关的程序化外观。棋盘同时用于 2D 操作界面和 3D sprite。
// board: 0=空，1=玩家 X，2=机关 O；长度不足 9 时按空盘处理。
QSize chessBoardSize();
QImage chessBoardImage(const QVector<int> &board);
QRectF chessCellRect(int index, const QSizeF &boardSize);

#endif // CHESSART_H
