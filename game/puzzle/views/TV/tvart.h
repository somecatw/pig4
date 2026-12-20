#ifndef TVART_H
#define TVART_H

#include <QImage>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>

// 301 电视雪花屏 puzzle 的程序化外观。
// 屏幕按手机九宫格编号 1..9：
//   1 2 3
//   4 5 6
//   7 8 9
// 每轮的格号顺序由 TVPuzzle 按普通码或隐藏码指定。
namespace TVArt
{
// 含电视外壳的画布，也是 2D 界面和 3D sprite 共用的外观。
QSize tvCanvasSize();
// 画布内的 4:3 屏幕区域。
QRectF tvScreenRect(const QSizeF &canvasSize);
// position 1..9；返回该格在屏幕区域中的矩形。
QRectF tvCellRect(int position, const QRectF &screenRect);

// 一帧纯雪花屏。
QImage tvSnowImage(quint32 seed);
// 带外壳/雪花/当前字符的完整电视画面。
QImage tvCanvasImage(quint32 seed, const QString &character, int position);
// 关机黑屏。
QImage tvOffImage();

QStringList tvSequenceCharacters();
}

#endif // TVART_H
