#pragma once

#include "puzzle.h"

QImage initialPortraitImage(const QString &marker);
Puzzle *createPortraitPuzzle(const PuzzleDef &def, MeshActor *sprite);
