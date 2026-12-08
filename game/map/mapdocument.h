#ifndef MAPDOCUMENT_H
#define MAPDOCUMENT_H

#include <QLineF>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>

class Door;
class Room;
class RoomManager;
struct Vec3;

struct MapDoor
{
    QString room;
    QString marker;
    QPointF position;
    Door *door = nullptr;
};

struct MapStair
{
    QPointF position;
    QPointF direction{0.0, -1.0};
};

struct MapRoom
{
    QString id;
    int floor = 0;
    QRectF rect;
    QList<QLineF> walls;
    QList<MapStair> stairs;
    Room *room = nullptr;
};

struct MapFloor
{
    int level = 0;
    QString label;
    QList<MapRoom> rooms;
    QList<MapDoor> doors;

    QRectF bounds() const;
};

// 从房间模型提取的平面图。房间内部墙线来自“包围盒近似整间房”的壳体
// object，绿色区域暂时使用 cell/span 的矩形；后续可替换为地板 polygon。
class MapDocument
{
public:
    bool build(RoomManager *roomManager);

    const QList<MapFloor> &floors() const { return m_floors; }
    // 所有楼层共用同一个 3×3 平面范围，不在每层重新自动适配。
    QRectF gridBounds() const { return m_gridBounds; }
    int floorIndexForLevel(int level) const;
    int floorIndexForWorld(const Vec3 &world) const;
    QPointF playerMapPoint(const Vec3 &world) const;
    QPointF playerMapDirection(const Vec3 &worldPos,
                               const Vec3 &worldDir) const;
    static QString floorLabel(int level);

private:
    void buildRoom(MapRoom &out, Room *room);
    void buildDoors(MapFloor &floor);

    RoomManager *m_roomManager = nullptr;
    float m_scale = 28.0f;
    QRectF m_gridBounds;
    QList<MapFloor> m_floors;
};

#endif // MAPDOCUMENT_H
