#include "mapdocument.h"

#include "assetmanager.h"
#include "door.h"
#include "room.h"
#include "roommanager.h"

#include <QHash>
#include <QSet>
#include <QVector>
#include <algorithm>
#include <cmath>

namespace {

Vec3 cross(const Vec3 &a, const Vec3 &b)
{
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

Vec3 sub(const Vec3 &a, const Vec3 &b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Vec3 roomLocalFromWorld(const Room *room, const Vec3 &world, float scale)
{
    const Transform inv = room->getGlobalTransform().inverseTransform();
    const Vec3 local = (world * inv.rotation + inv.translation) / scale;
    return local;
}

QPointF roomSourceToMap(const Room *room, float x, float z)
{
    const RoomDef &def = room->def;
    const float sx = std::max(1e-4f, room->localMax.x - room->localMin.x);
    const float sz = std::max(1e-4f, room->localMax.z - room->localMin.z);
    const float u = (x - room->localMin.x) / sx;
    const float v = (z - room->localMin.z) / sz;
    const float spanX = def.span[0] > 0.0f ? def.span[0] : 1.0f;
    const float spanZ = def.span[1] > 0.0f ? def.span[1] : 1.0f;
    return QPointF(def.cell[0] + u * spanX,
                   -(def.cell[1] + v * spanZ));
}

QRectF roomMapRect(const Room *room)
{
    const RoomDef &def = room->def;
    const float spanX = def.span[0] > 0.0f ? def.span[0] : 1.0f;
    const float spanZ = def.span[1] > 0.0f ? def.span[1] : 1.0f;
    return QRectF(def.cell[0], -(def.cell[1] + spanZ), spanX, spanZ);
}

} // namespace

QRectF MapFloor::bounds() const
{
    QRectF result;
    for (const MapRoom &room : rooms) {
        result = result.isNull() ? room.rect : result.united(room.rect);
    }
    return result;
}

QString MapDocument::floorLabel(int level)
{
    // 当前建筑的楼层 cell：1F=-2, 2F=-1, 3F=0, 5F=2, 6F=3。
    // 以后如果出现地下室，改成 building.json 的楼层表。
    return QString::number(level + 3) + QStringLiteral("F");
}

bool MapDocument::build(RoomManager *roomManager)
{
    m_roomManager = roomManager;
    m_floors.clear();
    if (roomManager == nullptr)
        return false;

    m_scale = roomManager->building().scale;
    QSet<int> levels;
    int minCol = 1 << 30, maxCol = -(1 << 30);
    int minRow = 1 << 30, maxRow = -(1 << 30);
    for (Room *room : roomManager->rooms()) {
        if (room == nullptr)
            continue;
        levels.insert(room->def.cell[2]);
        const RoomDef &def = room->def;
        const int spanX = std::max(1, int(std::ceil(def.span[0])));
        const int spanZ = std::max(1, int(std::ceil(def.span[1])));
        minCol = std::min(minCol, def.cell[0]);
        maxCol = std::max(maxCol, def.cell[0] + spanX);
        minRow = std::min(minRow, def.cell[1]);
        maxRow = std::max(maxRow, def.cell[1] + spanZ);
    }
    if (minCol <= maxCol && minRow <= maxRow) {
        // mapY = -row，所以 QRectF 的 y 从 -maxRow 开始。
        m_gridBounds = QRectF(minCol, -(maxRow - 1),
                              maxCol - minCol, maxRow - minRow);
    }

    QList<int> sorted = levels.values();
    std::sort(sorted.begin(), sorted.end());
    QHash<int, int> floorIndex;
    for (int level : sorted) {
        MapFloor floor;
        floor.level = level;
        floor.label = floorLabel(level);
        floorIndex.insert(level, m_floors.size());
        m_floors.append(floor);
    }

    for (Room *room : roomManager->rooms()) {
        if (room == nullptr)
            continue;
        const auto it = floorIndex.constFind(room->def.cell[2]);
        if (it == floorIndex.constEnd())
            continue;
        MapRoom mapRoom;
        buildRoom(mapRoom, room);
        m_floors[*it].rooms.append(mapRoom);
    }

    for (MapFloor &floor : m_floors)
        buildDoors(floor);
    return !m_floors.isEmpty();
}

void MapDocument::buildRoom(MapRoom &out, Room *room)
{
    out.id = room->def.id;
    out.floor = room->def.cell[2];
    out.room = room;
    out.rect = roomMapRect(room);

    // 房间壳：XZ 接近整间房、Y 接近整层高度。地板/天花板只有 1 单位厚，
    // 会被 Y 比例排除；家具也不会覆盖整个房间。
    const float roomW = room->localMax.x - room->localMin.x;
    const float roomH = room->localMax.y - room->localMin.y;
    const float roomD = room->localMax.z - room->localMin.z;
    if (roomW <= 0.0f || roomH <= 0.0f || roomD <= 0.0f)
        return;

    QSet<QString> seenSegments;
    if (room->sceneRoot != nullptr) {
        room->sceneRoot->forEach([&](MeshActor *actor) {
            if (actor == nullptr || actor->mesh.vertices.empty())
                return;
            const QString name = actor->objectName();
            if (name.startsWith(QStringLiteral("PH_"))
                || name.startsWith(QStringLiteral("INTERACT_"))) {
                return;
            }

            QVector<Vec3> local;
            local.reserve(int(actor->mesh.vertices.size()));
            Vec3 lo{1e30f, 1e30f, 1e30f};
            Vec3 hi{-1e30f, -1e30f, -1e30f};
            for (const Vertex &vertex : actor->mesh.vertices) {
                const Vec3 p = roomLocalFromWorld(room, vertex.pos, m_scale);
                local.push_back(p);
                lo.x = std::min(lo.x, p.x);
                lo.y = std::min(lo.y, p.y);
                lo.z = std::min(lo.z, p.z);
                hi.x = std::max(hi.x, p.x);
                hi.y = std::max(hi.y, p.y);
                hi.z = std::max(hi.z, p.z);
            }

            const float rx = (hi.x - lo.x) / roomW;
            const float ry = (hi.y - lo.y) / roomH;
            const float rz = (hi.z - lo.z) / roomD;
            if (rx < 0.90f || rz < 0.90f || ry < 0.60f)
                return;

            for (const Triangle &triangle : actor->mesh.triangles) {
                const Vec3 &a = local.at(triangle.vid[0]);
                const Vec3 &b = local.at(triangle.vid[1]);
                const Vec3 &c = local.at(triangle.vid[2]);
                Vec3 normal = cross(sub(b, a), sub(c, a));
                const float nlen = normal.len();
                if (nlen < 1e-5f)
                    continue;
                normal *= 1.0f / nlen;
                if (std::abs(normal.y) > 0.25f)
                    continue;

                const Vec3 *points[3] = {&a, &b, &c};
                for (int i = 0; i < 3; ++i) {
                    const Vec3 &p0 = *points[i];
                    const Vec3 &p1 = *points[(i + 1) % 3];
                    if (std::abs(p0.y - p1.y) > 0.5f)
                        continue;
                    const float dx = p0.x - p1.x;
                    const float dz = p0.z - p1.z;
                    if (dx * dx + dz * dz < 4.0f)
                        continue;

                    QPointF q0 = roomSourceToMap(room, p0.x, p0.z);
                    QPointF q1 = roomSourceToMap(room, p1.x, p1.z);
                    if (q0.x() > q1.x()
                        || (q0.x() == q1.x() && q0.y() > q1.y())) {
                        std::swap(q0, q1);
                    }
                    const QString key = QStringLiteral("%1,%2;%3,%4")
                        .arg(q0.x(), 0, 'f', 2).arg(q0.y(), 0, 'f', 2)
                        .arg(q1.x(), 0, 'f', 2).arg(q1.y(), 0, 'f', 2);
                    if (seenSegments.contains(key))
                        continue;
                    seenSegments.insert(key);
                    out.walls.append(QLineF(q0, q1));
                }
            }
        });
    }

    // 楼梯是房间里的独立 object（当前资产为 StraightStair*），不是门。
    // 只在本房间内找，按 object 的源坐标包围盒中心画楼梯图标。
    QSet<QString> stairCenters;
    if (room->sceneRoot != nullptr) {
        room->sceneRoot->forEach([&](MeshActor *actor) {
            if (actor == nullptr || actor->mesh.vertices.empty())
                return;
            const QString name = actor->objectName();
            if (!name.contains(QStringLiteral("stair"), Qt::CaseInsensitive)
                && !name.contains(QStringLiteral("楼梯"))) {
                return;
            }
            QVector<Vec3> points;
            points.reserve(int(actor->mesh.vertices.size()));
            Vec3 lo{1e30f, 1e30f, 1e30f};
            Vec3 hi{-1e30f, -1e30f, -1e30f};
            for (const Vertex &vertex : actor->mesh.vertices) {
                const Vec3 p = roomLocalFromWorld(room, vertex.pos, m_scale);
                points.push_back(p);
                lo.x = std::min(lo.x, p.x);
                lo.y = std::min(lo.y, p.y);
                lo.z = std::min(lo.z, p.z);
                hi.x = std::max(hi.x, p.x);
                hi.y = std::max(hi.y, p.y);
                hi.z = std::max(hi.z, p.z);
            }

            // 楼梯的 XZ 投影是长条；长边就是楼梯方向。再用两端平均高度
            // 判断上楼方向，箭头指向高处。
            const float width = hi.x - lo.x;
            const float depth = hi.z - lo.z;
            QPointF direction(1.0, 0.0);
            if (width >= depth) {
                const float mid = (lo.x + hi.x) * 0.5f;
                float lowY = 0.0f, highY = 0.0f;
                int lowCount = 0, highCount = 0;
                for (const Vec3 &p : points) {
                    if (p.x < mid) {
                        lowY += p.y;
                        ++lowCount;
                    } else {
                        highY += p.y;
                        ++highCount;
                    }
                }
                const bool highEnd = lowCount == 0 || highCount == 0
                    || (highY / highCount) > (lowY / lowCount);
                direction = QPointF(highEnd ? 1.0 : -1.0, 0.0);
            } else {
                const float mid = (lo.z + hi.z) * 0.5f;
                float lowZ = 0.0f, highZ = 0.0f;
                int lowCount = 0, highCount = 0;
                for (const Vec3 &p : points) {
                    if (p.z < mid) {
                        lowZ += p.y;
                        ++lowCount;
                    } else {
                        highZ += p.y;
                        ++highCount;
                    }
                }
                const bool highEnd = lowCount == 0 || highCount == 0
                    || (highZ / highCount) > (lowZ / lowCount);
                // mapY = -z，所以 z 正向对应地图 -y。
                direction = QPointF(0.0, highEnd ? -1.0 : 1.0);
            }

            const QPointF point = roomSourceToMap(
                room, (lo.x + hi.x) * 0.5f, (lo.z + hi.z) * 0.5f);
            const QString key = QStringLiteral("%1,%2")
                .arg(point.x(), 0, 'f', 2).arg(point.y(), 0, 'f', 2);
            if (!stairCenters.contains(key)) {
                stairCenters.insert(key);
                out.stairs.append({point, direction});
            }
        });
    }
}

void MapDocument::buildDoors(MapFloor &floor)
{
    if (m_roomManager == nullptr)
        return;
    for (Door *door : m_roomManager->doors()) {
        if (door == nullptr || door->isWindow())
            continue;
        Room *room = m_roomManager->room(door->roomId());
        if (room == nullptr || room->def.cell[2] != floor.level)
            continue;
        const Vec3 world = door->colliderTransform().translation;
        const Vec3 local = roomLocalFromWorld(room, world, m_scale);
        MapDoor entry;
        entry.room = door->roomId();
        entry.marker = door->markerId();
        entry.position = roomSourceToMap(room, local.x, local.z);
        entry.door = door;
        floor.doors.append(entry);
    }
}

int MapDocument::floorIndexForLevel(int level) const
{
    for (int i = 0; i < m_floors.size(); ++i) {
        if (m_floors.at(i).level == level)
            return i;
    }
    return -1;
}

int MapDocument::floorIndexForWorld(const Vec3 &world) const
{
    if (m_roomManager == nullptr)
        return -1;
    Room *room = m_roomManager->roomAt(world);
    if (room == nullptr)
        return -1;
    return floorIndexForLevel(room->def.cell[2]);
}

QPointF MapDocument::playerMapPoint(const Vec3 &world) const
{
    if (m_roomManager == nullptr)
        return {};
    Room *room = m_roomManager->roomAt(world);
    if (room == nullptr)
        return {};
    const Vec3 local = roomLocalFromWorld(room, world, m_scale);
    return roomSourceToMap(room, local.x, local.z);
}

QPointF MapDocument::playerMapDirection(const Vec3 &worldPos,
                                        const Vec3 &worldDir) const
{
    if (m_roomManager == nullptr)
        return {};
    Room *room = m_roomManager->roomAt(worldPos);
    if (room == nullptr)
        return {};
    // 地图布局来自 room source 坐标；朝向也必须先经过房间的逆变换。
    // 整栋楼的 flipX 是绕 X 轴 180°，漏掉它会让方向的 Z 分量反号。
    const Transform inv = room->getGlobalTransform().inverseTransform();
    const Vec3 local = worldDir * inv.rotation;
    return QPointF(local.x, -local.z);
}
