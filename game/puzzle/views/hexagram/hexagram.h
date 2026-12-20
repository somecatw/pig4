#pragma once

#include "puzzle.h"

QImage initialHexagramImage(const QString &marker);
Puzzle *createHexagramPuzzle(const PuzzleDef &def, MeshActor *sprite);
