#include "keypadart.h"

#include <QPainter>

QRectF keypadKeyRect(int index)
{
    return {19.0 + 76 * (index % 3), 19.0 + 76 * (index / 3), 60, 60};
}

QImage keypadPuzzleImage(const QString &pressed, KeypadTheme theme)
{
    // 303、娱乐室和泳池共用底板、字形和两帧按键，泳池换成蓝色。
    const bool blue = theme == KeypadTheme::Blue;
    const QColor raised = blue ? QColor(0x3f, 0x5d, 0x71) : QColor(0x71, 0x53, 0x3f);
    const QColor recessed = blue ? QColor(0x10, 0x2c, 0x3f) : QColor(0x3b, 0x22, 0x0b);
    QImage image(KeypadSize * 2, KeypadSize * 2, QImage::Format_RGB32);
    image.fill(blue ? QColor(0x25, 0x3a, 0x48) : QColor(0x43, 0x30, 0x22));
    QPainter p(&image);
    p.scale(2, 2);
    const auto bevel = [&p](const QRectF &rect, bool down) {
        const QColor light(204, 204, 204), dark(Qt::black);
        p.setPen(QPen(down ? dark : light, 2));
        p.drawLine(rect.bottomLeft(), rect.topLeft());
        p.drawLine(rect.topLeft(), rect.topRight());
        p.setPen(QPen(down ? light : dark, 2));
        p.drawLine(rect.topRight(), rect.bottomRight());
        p.drawLine(rect.bottomRight(), rect.bottomLeft());
    };
    bevel({1, 1, KeypadSize - 2, KeypadSize - 2}, false);
    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(33);
    p.setFont(font);
    for (int i = 0; i < 9; ++i) {
        const QRectF rect = keypadKeyRect(i);
        const QString digit = QString::number(i + 1);
        const bool down = pressed.contains(digit);
        p.fillRect(rect, down ? recessed : raised);
        bevel(rect, down);
        p.setPen(QColor(153, 153, 153));
        p.drawText(rect, Qt::AlignCenter, digit);
    }
    return image;
}
