#pragma once

#include "puzzle.h"

QImage initialMahjongImage();
Puzzle *createMahjongPuzzle(const PuzzleDef &def, MeshActor *sprite);
