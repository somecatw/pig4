#ifndef MAPDOCUMENT_H
#define MAPDOCUMENT_H

#include <QLineF>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>

class Door;
class MapState;
class Room;
class RoomManager;
class Vec3;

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
    QString name;
    int floor = 0;
    QRectF rect;
    QList<MapStair> stairs;
    Room *room = nullptr;
};

struct MapFloor
{
    int level = 0;
    QString label;
    QList<MapRoom> rooms;
    // 已合并近重合双面墙线的楼层墙线。
    QList<QLineF> walls;
    QList<MapDoor> doors;

    QRectF bounds() const;
};

// 从房间模型提取的平面图。房间内部墙线来自“包围盒近似整间房”的壳体 object
class MapDocument
{
public:
    // state 为空时显示全部房间；传入 MapState 后只显示访问过的房间。
    bool build(RoomManager *roomManager, const MapState *state = nullptr);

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
    void buildRoom(MapRoom &out, Room *room, QList<QLineF> &walls);
    void buildDoors(MapFloor &floor);
    bool roomRotates(const Room *room) const;
    QPointF rotatePoint(const QPointF &point) const;
    QPointF roomPoint(const Room *room, float x, float z) const;

    RoomManager *m_roomManager = nullptr;
    const MapState *m_state = nullptr;
    float m_scale = 28.0f;
    QRectF m_gridBounds;
    bool m_rotated = false;
    QPointF m_rotationCenter;
    QList<MapFloor> m_floors;
};

#endif // MAPDOCUMENT_H
