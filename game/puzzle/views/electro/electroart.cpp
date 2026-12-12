#include "electroart.h"

#include "itemicons.h"

#include <QPainter>
#include <QPolygonF>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace {

const QImage &panelBackground()
{
    static const QImage image = ItemIcons::imageIcon(QStringLiteral("elec1.png"));
    return image;
}

const QImage &greenLight()
{
    static const QImage image = ItemIcons::imageIcon(QStringLiteral("elec2.png"));
    return image;
}

const QImage &redLight()
{
    static const QImage image = ItemIcons::imageIcon(QStringLiteral("elec3.png"));
    return image;
}

constexpr int LightSize = 72;

} // namespace

int ElectroArt::lightCenterX(int column)
{
    // 参考图的灯位按 450:400 横向拉伸（3:2 画布）。
    static const int centers[4] = {69, 172, 277, 380};
    return centers[std::clamp(column, 0, 3)];
}

int ElectroArt::lightCenterY(int row)
{
    static const int centers[2] = {90, 209};
    return centers[std::clamp(row, 0, 1)];
}

QImage ElectroArt::panelImage(int bits)
{
    const QImage &background = panelBackground();
    QImage image;
    if (background.isNull()) {
        image = QImage(CanvasWidth, CanvasHeight, QImage::Format_ARGB32);
        image.fill(QColor(60, 56, 52));
    } else {
        image = background.scaled(CanvasWidth, CanvasHeight,
                                  Qt::IgnoreAspectRatio,
                                  Qt::SmoothTransformation)
                    .convertToFormat(QImage::Format_ARGB32);
    }

    QPainter painter(&image);
    for (int i = 0; i < 8; ++i) {
        const QImage &light = (bits & (1 << i)) ? greenLight() : redLight();
        if (light.isNull())
            continue;
        painter.drawImage(lightCenterX(i % 4) - LightSize / 2,
                          lightCenterY(i / 4) - LightSize / 2, light);
    }
    return image;
}

QImage ElectroArt::clueImage(const QString &pattern)
{
    QImage image(CanvasWidth, CanvasHeight, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    if (pattern.isEmpty())
        return image;

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QPen pen(Qt::black);
    pen.setWidthF(4.0);
    pen.setJoinStyle(Qt::RoundJoin);

    const qreal radius = 31.0;
    for (int i = 0; i < 8; ++i) {
        // 顶点从正右方开始，得到上下两条边平行地面的六边形。
        QPolygonF hexagon;
        for (int k = 0; k < 6; ++k) {
            const qreal angle = qDegreesToRadians(60.0 * k);
            hexagon << QPointF(lightCenterX(i % 4) + radius * std::cos(angle),
                               lightCenterY(i / 4) + radius * std::sin(angle));
        }
        const bool filled = i < pattern.size()
            && pattern.at(i) == QLatin1Char('1');
        painter.setPen(pen);
        painter.setBrush(filled ? QBrush(Qt::black) : QBrush(Qt::NoBrush));
        painter.drawPolygon(hexagon);
    }
    return image;
}
