#include "cubeart.h"

#include "itemicons.h"

#include <QFont>
#include <QPainter>
#include <algorithm>

namespace {

constexpr int CanvasWidth = 548;
constexpr int CanvasHeight = 400;
const QColor ScreenBlue(10, 42, 76);

QRectF gridCellRect(int gridIndex, const QSizeF &canvasSize)
{
    const qreal side = qMin(canvasSize.width(), canvasSize.height());
    const qreal cell = side * 0.19;
    const qreal gap = side * 0.055;
    const qreal total = cell * 3.0 + gap * 2.0;
    const qreal x0 = (canvasSize.width() - total) * 0.5;
    const qreal y0 = (canvasSize.height() - total) * 0.5;
    return QRectF(x0 + (gridIndex % 3) * (cell + gap),
                  y0 + (gridIndex / 3) * (cell + gap), cell, cell);
}

void drawCenteredText(QPainter &painter, const QRectF &rect,
                      const QString &text, qreal pixelSize)
{
    QFont font = painter.font();
    font.setFamily(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(int(pixelSize));
    painter.setFont(font);
    painter.drawText(rect, Qt::AlignCenter, text);
}

} // namespace

namespace CubeArt {

QSize canvasSize()
{
    return {CanvasWidth, CanvasHeight};
}

QRectF cellRect(int button, const QSizeF &canvasSize)
{
    if (button < 0 || button >= ButtonCount)
        return {};
    return gridCellRect(button < 4 ? button : button + 1, canvasSize);
}

QImage gridImage(const QVector<bool> &pressed)
{
    const QSize size = canvasSize();
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(ScreenBlue);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QSizeF canvas(size);
    for (int i = 0; i < ButtonCount; ++i) {
        const QRectF rect = cellRect(i, canvas);
        const bool on = pressed.size() > i && pressed.at(i);
        painter.setPen(Qt::NoPen);
        painter.setBrush(on ? QColor(255, 255, 255) : QColor(0, 0, 0));
        painter.drawRect(rect);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(255, 255, 255),
                            std::max(2.0, rect.width() * 0.045)));
        painter.drawRect(rect);
    }

    const QRectF center = gridCellRect(4, canvas);
    const QImage hand = ItemIcons::imageIcon(QStringLiteral("hand_icon.png"));
    if (!hand.isNull()) {
        const QSize scaled = hand.size().scaled(center.size().toSize(),
                                                Qt::KeepAspectRatio);
        const QRectF target(center.center().x() - scaled.width() * 0.5,
                            center.center().y() - scaled.height() * 0.5,
                            scaled.width(), scaled.height());
        painter.drawImage(target, hand);
    }
    return img;
}

QRectF okRect(const QSizeF &canvasSize)
{
    return QRectF(canvasSize.width() * 0.25, canvasSize.height() * 0.74,
                  canvasSize.width() * 0.5, canvasSize.height() * 0.13);
}

QImage panelImage(bool rotated)
{
    const QSize size = canvasSize();
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(ScreenBlue);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setPen(QColor(255, 255, 255));

    const qreal w = size.width();
    const qreal h = size.height();
    drawCenteredText(painter, QRectF(0, h * 0.08, w, h * 0.11),
                     QStringLiteral("魔方控制系统"), h * 0.075);
    drawCenteredText(painter, QRectF(0, h * 0.19, w, h * 0.11),
                     QStringLiteral("Cube control system"), h * 0.07);

    const QImage cube = ItemIcons::imageIcon(rotated
                                                 ? QStringLiteral("cube2.png")
                                                 : QStringLiteral("cube1.png"));
    if (!cube.isNull()) {
        const qreal boxHeight = h * 0.40;
        const qreal boxWidth = boxHeight * cube.width() / cube.height();
        painter.drawImage(QRectF((w - boxWidth) * 0.5, h * 0.33,
                                 boxWidth, boxHeight), cube);
    }

    drawCenteredText(painter, okRect(QSizeF(size)),
                     rotated ? QStringLiteral("魔方复位")
                             : QStringLiteral("转动魔方"),
                     h * 0.078);
    return img;
}

} // namespace CubeArt
