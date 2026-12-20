#pragma once

#include "puzzle.h"

QImage initialEyeChartImage(const QString &marker);
Puzzle *createEyeChartPuzzle(const PuzzleDef &def, MeshActor *sprite);
