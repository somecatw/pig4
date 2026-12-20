#pragma once

#include "puzzle.h"

QImage initialDartboardImage();
Puzzle *createDartboardPuzzle(const PuzzleDef &def, MeshActor *sprite);
