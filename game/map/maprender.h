#ifndef MAPRENDER_H
#define MAPRENDER_H

#include <QPointF>
#include <QRectF>
#include <QSizeF>

class Camera;
class MapDocument;
struct MapFloor;
class QPainter;

struct MapProjection
{
    qreal scale = 1.0;
    QPointF center;
    QSizeF viewport;

    // 地图整体顺时针旋转 90°：地图 y（北）朝屏幕右，地图 x 朝屏幕下。
    QPointF toScreen(const QPointF &p) const;
    QRectF toScreen(const QRectF &r) const;
};

struct MapRenderStyle
{
    qreal wallWidth = 2.0;
    qreal doorSize = 14.0 * 1.4;
    qreal doorPenWidth = 1.3;
    qreal stairScale = 1.0;
    qreal playerLength = 17.0;
    qreal playerHalfWidth = 7.0;
};

void drawMapFloor(QPainter &painter,
                  const MapFloor &floor,
                  const MapProjection &proj,
                  const MapRenderStyle &style = {});

void drawMapPlayer(QPainter &painter,
                   const MapDocument &document,
                   const Camera *camera,
                   int floorIndex,
                   const MapProjection &proj,
                   const MapRenderStyle &style = {});

#endif // MAPRENDER_H
