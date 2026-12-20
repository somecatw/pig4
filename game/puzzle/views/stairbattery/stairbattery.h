#pragma once

#include "puzzle.h"

QImage initialStairBatteryImage(const PuzzleDef &def);
Puzzle *createStairBatteryPuzzle(const PuzzleDef &def, MeshActor *sprite);
