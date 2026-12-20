#pragma once

#include <QImage>

namespace HexagramArt {
enum class Cover { Closed, Available, Taken };
QImage button(int floor);
QImage board(int variant, Cover state);
QImage photo(Cover state);
}
