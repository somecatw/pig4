#pragma once

#include "puzzle.h"

QImage initialComputerImage();
QImage securityWarningImage();
PuzzleView *createSecurityWarningView(QWidget *parent);
Puzzle *createComputerPuzzle(const PuzzleDef &def, MeshActor *sprite);
