#include "maprender.h"

#include "door.h"
#include "mapdocument.h"
#include "stage3d.h"

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <algorithm>
#include <cmath>

namespace {

QColor keyLockColor(const QString &lockId)
{
    if (lockId == QStringLiteral("key_1"))
        return QColor(0xff, 0x00, 0x00);
    if (lockId == QStringLiteral("key_2"))
        return QColor(0xff, 0xff, 0xff);
    if (lockId == QStringLiteral("key_3"))
        return QColor(0x00, 0x00, 0xff);
    if (lockId == QStringLiteral("key_4"))
        return QColor(0x00, 0xff, 0x00);
    if (lockId == QStringLiteral("key_5"))
        return QColor(0x00, 0xff, 0xff);
    if (lockId == QStringLiteral("key_6"))
        return QColor(0xff, 0x00, 0xff);
    if (lockId == QStringLiteral("key_7"))
        return QColor(0x99, 0x00, 0xff);
    if (lockId == QStringLiteral("key_8"))
        return QColor(0xff, 0x66, 0x00);
    if (lockId == QStringLiteral("key_9"))
        return QColor(0x00, 0x99, 0xff);
    if (lockId == QStringLiteral("silver_key"))
        return QColor(0xc0, 0xc0, 0xc0);
    return QColor(0x88, 0x88, 0x88);
}

bool numericKey(const QString &lockId, int *number)
{
    if (number == nullptr || !lockId.startsWith(QStringLiteral("key_")))
        return false;
    bool ok = false;
    const int value = lockId.mid(4).toInt(&ok);
    if (!ok || value <= 0)
        return false;
    *number = value;
    return true;
}

QColor contrastTextColor(const QColor &background)
{
    const float luminance = 0.299f * background.redF()
                          + 0.586f * background.greenF()
                          + 0.114f * background.blueF();
    return luminance >= 0.5f ? QColor(Qt::black) : QColor(Qt::white);
}

void drawDoorSymbol(QPainter &painter,
                    const QRectF &rect,
                    const Door *door,
                    qreal penWidth)
{
    painter.setBrush(Qt::NoBrush);
    if (door == nullptr || !door->isLocked()) {
        // 未锁定：白框 + 黑色正方形。
        painter.setPen(QPen(Qt::white, penWidth, Qt::SolidLine));
        painter.setBrush(Qt::black);
        painter.drawRect(rect);
        return;
    }

    if (door->lockType() == QStringLiteral("key")) {
        const QString lockId = door->lockId();
        const QColor fill = keyLockColor(lockId);
        painter.setPen(QPen(Qt::black, penWidth, Qt::SolidLine));
        painter.setBrush(fill);
        painter.drawRect(rect);

        int number = 0;
        if (numericKey(lockId, &number)) {
            QFont font = painter.font();
            font.setPixelSize(std::max(7, int(rect.height() * 0.72)));
            font.setBold(true);
            painter.setFont(font);
            painter.setPen(contrastTextColor(fill));
            painter.drawText(rect, Qt::AlignCenter, QString::number(number));
        }
        return;
    }

    // 非钥匙锁：黑框 + 0xffcc00，并从右上到左下画一条黑对角线。
    painter.setPen(QPen(Qt::black, penWidth, Qt::SolidLine));
    painter.setBrush(QColor(0xff, 0xcc, 0x00));
    painter.drawRect(rect);
    painter.setPen(QPen(Qt::black, std::max(1.0, penWidth - 0.1), Qt::SolidLine));
    painter.drawLine(rect.topRight(), rect.bottomLeft());
}

void drawStairSymbol(QPainter &painter,
                     const QPointF &screenPos,
                     const QPointF &mapDirection,
                     qreal scale)
{
    QPointF screenDirection(mapDirection.y(), mapDirection.x());
    const qreal len = std::hypot(screenDirection.x(), screenDirection.y());
    if (len < 1e-4)
        screenDirection = QPointF(0.0, -1.0);
    else
        screenDirection /= len;
    const qreal angle = std::atan2(screenDirection.x(), -screenDirection.y())
                      * 180.0 / 3.14159265358979323846;

    const qreal halfWidth = 14.0 * scale;
    const qreal halfHeight = 23.0 * scale;
    constexpr int treadCount = 9;
    painter.save();
    painter.translate(screenPos);
    painter.rotate(angle);
    QRectF stairRect(-halfWidth, -halfHeight,
                     halfWidth * 2.0, halfHeight * 2.0);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(Qt::black, std::max(0.8, 1.15 * scale), Qt::SolidLine));
    for (int i = 0; i < treadCount; ++i) {
        const qreal y = stairRect.top()
            + stairRect.height() * i / (treadCount - 1);
        painter.drawLine(QPointF(stairRect.left(), y),
                         QPointF(stairRect.right(), y));
    }
    const QPointF centerTop(stairRect.center().x(), stairRect.top());
    const QPointF centerBottom(stairRect.center().x(), stairRect.bottom());
    painter.drawLine(centerTop, centerBottom);
    painter.drawLine(centerTop,
                     QPointF(centerTop.x() - 4.0 * scale,
                             centerTop.y() + 7.0 * scale));
    painter.drawLine(centerTop,
                     QPointF(centerTop.x() + 4.0 * scale,
                             centerTop.y() + 7.0 * scale));
    painter.setBrush(Qt::black);
    painter.setPen(Qt::NoPen);
    const qreal dotRadius = std::max(1.2, 2.0 * scale);
    painter.drawEllipse(QPointF(centerBottom.x(),
                                centerBottom.y() - 2.0 * scale),
                        dotRadius, dotRadius);
    painter.restore();
}

} // namespace

QPointF MapProjection::toScreen(const QPointF &p) const
{
    return QPointF(viewport.width() * 0.5 + (p.y() - center.y()) * scale,
                   viewport.height() * 0.5 + (p.x() - center.x()) * scale);
}

QRectF MapProjection::toScreen(const QRectF &r) const
{
    const QPointF a = toScreen(r.topLeft());
    const QPointF b = toScreen(r.bottomRight());
    return QRectF(QPointF(std::min(a.x(), b.x()), std::min(a.y(), b.y())),
                  QPointF(std::max(a.x(), b.x()), std::max(a.y(), b.y())));
}

void drawMapFloor(QPainter &painter,
                  const MapFloor &floor,
                  const MapProjection &proj,
                  const MapRenderStyle &style)
{
    // 绿色可行走区域。当前先用 cell/span 矩形；墙体壳来自 OBJ。
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 196, 0));
    for (const MapRoom &room : floor.rooms)
        painter.drawRect(proj.toScreen(room.rect));

    // 黑色墙线。
    QPen wallPen(Qt::black);
    wallPen.setWidthF(style.wallWidth);
    painter.setPen(wallPen);
    for (const QLineF &wall : floor.walls)
        painter.drawLine(proj.toScreen(wall.p1()), proj.toScreen(wall.p2()));

    // 门：未解锁白框黑块；钥匙锁用对应颜色并显示数字；
    // 非钥匙锁用黑框黄底和一条斜线。
    const qreal size = style.doorSize;
    for (const MapDoor &mapDoor : floor.doors) {
        const QPointF p = proj.toScreen(mapDoor.position);
        QRectF r(p.x() - size * 0.5, p.y() - size * 0.5, size, size);
        drawDoorSymbol(painter, r, mapDoor.door, style.doorPenWidth);
    }
    painter.setFont(QFont());

    // 楼梯照室内平面图的符号画：横向踏步 + 中线箭头 + 起点圆点。
    for (const MapRoom &room : floor.rooms) {
        for (const MapStair &stair : room.stairs) {
            drawStairSymbol(painter, proj.toScreen(stair.position),
                            stair.direction, style.stairScale);
        }
    }
}

void drawMapPlayer(QPainter &painter,
                   const MapDocument &document,
                   const Camera *camera,
                   int floorIndex,
                   const MapProjection &proj,
                   const MapRenderStyle &style)
{
    if (camera == nullptr
        || document.floorIndexForWorld(camera->camInfo.pos) != floorIndex) {
        return;
    }

    const QPointF point = document.playerMapPoint(camera->camInfo.pos);
    if (point.isNull())
        return;

    const QPointF mapDirection = document.playerMapDirection(
        camera->camInfo.pos, camera->camInfo.frame.axisZ);
    QPointF direction(mapDirection.y(), mapDirection.x());
    const qreal len = std::hypot(direction.x(), direction.y());
    if (len < 1e-4)
        direction = QPointF(0.0, -1.0);
    else
        direction /= len;
    const QPointF side(-direction.y(), direction.x());

    const QPointF p = proj.toScreen(point);
    QPolygonF arrow;
    arrow << p + direction * style.playerLength
          << p - direction * style.playerLength * 0.5 + side * style.playerHalfWidth
          << p - direction * style.playerLength * 0.5 - side * style.playerHalfWidth;
    painter.setBrush(QColor(255, 0, 220));
    painter.setPen(QPen(Qt::black, 1.0));
    painter.drawPolygon(arrow);
}
