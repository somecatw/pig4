#pragma once

#include "puzzle.h"

QImage initialDeathSongImage(const QString &marker);
Puzzle *createDeathSongPuzzle(const PuzzleDef &def, MeshActor *sprite);
