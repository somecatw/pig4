#include "newsart.h"

#include <QFont>
#include <QFontDatabase>
#include <QPainter>
#include <QtMath>

namespace {

constexpr qreal CenterX = 260.0;
constexpr qreal CenterY = 260.0;
constexpr qreal PanelRadius = 238.0;
constexpr qreal BoltRingRadius = 168.0;
constexpr qreal BoltRadius = 27.0;

const QColor PanelColor(0x6a, 0x42, 0x1b);
const QColor PanelRim(0x3f, 0x25, 0x0d);
const QColor BoltDark(0x0f, 0x0f, 0x0f);
const QColor BoltRed(0xc0, 0x1c, 0x1c);
const QColor GearDark(0x10, 0x10, 0x10);
const QColor GearSolved(0xb4, 0xb4, 0xb2);

qreal boltAngle(int index)
{
    return qDegreesToRadians(-90.0 + 45.0 * index);
}

// 花体 N：优先用系统里的手写/花体字体，都没有就退回默认字体。
QFont scriptFont(int pixelSize)
{
    static const QString family = [] {
        const QStringList candidates = {
            // QStringLiteral("ScriptS"),
            // QStringLiteral("Script"),
            QStringLiteral("French Script MT"),
            QStringLiteral("Script MT Bold"),
            QStringLiteral("Vladimir Script"),
            QStringLiteral("Gabriola")
        };
        const QStringList families = QFontDatabase::families();
        for (const QString &name : candidates) {
            if (families.contains(name, Qt::CaseInsensitive))
                return name;
        }
        return QString();
    }();

    QFont font;
    if (!family.isEmpty())
        font.setFamily(family);
    font.setPixelSize(pixelSize);
    return font;
}

void drawGear(QPainter &painter, const QColor &color)
{
    const QPointF center(CenterX, CenterY);
    painter.save();
    painter.translate(center);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    for (int i = 0; i < 8; ++i) {
        painter.save();
        painter.rotate(i * 45.0);
        painter.drawRoundedRect(QRectF(-11, -69, 22, 24), 2, 2);
        painter.restore();
    }
    painter.drawEllipse(QPointF(0, 0), 51, 51);
    // 中心孔露出下面的棕色盘面。
    painter.setBrush(PanelColor);
    painter.drawEllipse(QPointF(0, 0), 21, 21);
    painter.restore();
}

} // namespace

namespace News {

QPointF boltCenter(int index)
{
    const qreal angle = boltAngle(index);
    return {CenterX + BoltRingRadius * std::cos(angle),
            CenterY + BoltRingRadius * std::sin(angle)};
}

int boltAt(const QPointF &pos)
{
    for (int i = 0; i < BoltCount; ++i) {
        const QPointF d = pos - boltCenter(i);
        if (d.x() * d.x() + d.y() * d.y() <= BoltRadius * BoltRadius)
            return i;
    }
    return -1;
}

QVector<int> solutionOrder(int northIndex)
{
    const int north = ((northIndex % BoltCount) + BoltCount) % BoltCount;
    return {north, (north + 2) % BoltCount, (north + 6) % BoltCount,
            (north + 4) % BoltCount};
}

QImage panelImage(int northIndex, bool solved, const QVector<int> &pressed)
{
    QImage image(CanvasWidth, CanvasHeight, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QPointF center(CenterX, CenterY);
    painter.setPen(QPen(PanelRim, 4));
    painter.setBrush(PanelColor);
    painter.drawEllipse(center, PanelRadius, PanelRadius);

    drawGear(painter, solved ? GearSolved : GearDark);

    const int north = ((northIndex % BoltCount) + BoltCount) % BoltCount;
    for (int i = 0; i < BoltCount; ++i) {
        const QPointF pos = boltCenter(i);
        const bool isPressed = pressed.contains(i);
        painter.setPen(QPen(QColor(0x1a, 0x12, 0x0a), 3));
        painter.setBrush(isPressed ? BoltRed : BoltDark);
        painter.drawEllipse(pos, BoltRadius, BoltRadius);

        if (i != north)
            continue;
        // 花体 N 随螺栓位置旋转：顶端朝圆心，和原版一致。
        painter.save();
        painter.translate(pos);
        painter.rotate(180.0 + 45.0 * i);
        painter.setFont(scriptFont(34));
        painter.setPen(Qt::white);
        painter.drawText(QRectF(-BoltRadius, -BoltRadius,
                                BoltRadius * 2, BoltRadius * 2),
                         Qt::AlignCenter, QStringLiteral("N"));
        painter.restore();
    }

    return image;
}

} // namespace News
