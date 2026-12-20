#ifndef KEYPADART_H
#define KEYPADART_H

#include <QImage>

// 3×3 keypad 的 2D 外观。世界里的 sprite 和放大的操作界面共用同一张图。
inline constexpr int KeypadSize = 250;
inline constexpr int KeypadPanelSize = 375;
enum class KeypadTheme { Brown, Blue };
QRectF keypadKeyRect(int index);
QImage keypadPuzzleImage(const QString &pressed = {}, KeypadTheme theme = KeypadTheme::Brown);

#endif // KEYPADART_H
