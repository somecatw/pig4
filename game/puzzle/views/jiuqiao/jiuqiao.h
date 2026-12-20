#pragma once

#include "puzzle.h"
#include <QStringList>

namespace Jiuqiao
{
// 顺序对应原作物品 11–19。前八格的编号和朝向见元件 833。
inline const QStringList ids{"shard_pink", "shard_orange", "shard_cyan", "shard_blue",
                             "shard_red", "shard_yellow", "shard_purple", "shard_green",
                             "shard_sky_blue"};
inline constexpr int Center = 8;

QImage panelImage(const QStringList &hints, const QStringList &pieces, bool solved, bool taken);
PuzzleView *createView(QWidget *parent);
}

QImage initialJiuqiaoImage();
Puzzle *createJiuqiaoPuzzle(const PuzzleDef &def, MeshActor *sprite);
