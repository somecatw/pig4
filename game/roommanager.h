#ifndef ROOMMANAGER_H
#define ROOMMANAGER_H

#include <QElapsedTimer>
#include <memory>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include "buildingmanifest.h"
#include "doorsystem.h"
#include "dynamiccodes.h"
#include "gameevents.h"
#include "room.h"

class ItemDatabase;
class Puzzle;
class RoomLighting;
class WorldState;
class Stage3D;
struct ObjPart;
struct RoomMarker;

// 读取 building.json，加载每个房间，按非 PH AABB 归一化到 grid cell。
// 目前一次性加载所有房间；后续 streaming/active-room 在此基础上加。
class RoomManager
{
public:
    explicit RoomManager(Stage3D *stage);
    ~RoomManager();

    // 道具库/世界状态由 MainWindow 在 beginBuilding 之前注入。
    // 拾取物贴图按 item id 生成；机关通过 WorldState 查询事实/resolver。
    void setItemDatabase(const ItemDatabase *db) { m_itemDb = db; }
    void setWorldState(WorldState *world) { m_worldState = world; }

    bool beginBuilding(const QString &path, bool async);
    // 每次由主线程推进一个时间片。返回百分比，100 表示就绪，-1 表示失败。
    int advanceBuilding();

    Room *room(const QString &id) const;
    QList<Room*> rooms() const { return m_roomOrder; }
    const QList<Door*> &doors() const { return m_doorSystem.doors(); }
    const QList<Puzzle*> &puzzles() const { return m_puzzles; }
    // 新游戏重置：丢弃全部机关实例，按 building.json 重新生成（动态密码重掷）。
    void resetPuzzles();
    QList<InteractTarget> &interactables() { return m_interactables; }
    const QList<InteractTarget> &interactables() const { return m_interactables; }
    InteractTarget *findInteractableById(const QString &id);
    DoorSystem *doorSystem() { return &m_doorSystem; }
    const DoorSystem *doorSystem() const { return &m_doorSystem; }
    GameEvents &events() { return m_events; }
    DynamicCodeRegistry &dynamicCodes() { return m_dynamicCodes; }
    const DynamicCodeRegistry &dynamicCodes() const { return m_dynamicCodes; }
    const GameEvents &events() const { return m_events; }
    const BuildingDef &building() const { return m_def; }
    GameObject *buildingRoot() const { return m_buildingRoot; }
    QString buildingDir() const { return m_dir; }

    // portal 与房间源坐标转换：进入点按目标房间自己的 OBJ 坐标书写。
    const PortalDef *portalFor(const Room *room, const QString &marker) const;
    Vec3 roomSourceToWorld(const Room *room, const Vec3 &sourcePos) const;
    // 仅在房间初始化期间使用，此时场景网格仍为 OBJ 坐标。
    static float castRoomRay(const Room *room, const Vec3 &origin, const Vec3 &dir,
                             float maxDist, Vec3 *hitNormal = nullptr);
    Room *roomAt(const Vec3 &worldPos) const;

    // L2：以当前镜头房间为根，沿未锁的门窗和畅通的楼梯扩展两跳。
    void updateRenderRooms(const QString &currentRoomId);
    void refreshRenderRoomsIfNeeded();
    QStringList renderRoomIds() const { return m_renderRoomIds; }
    // 低频周期触发：让离开超过防抖冷却时间的远端房间按 LRU 卸载贴图。
    void tickTextureStreaming();

    // L1：按房间建立静态 BVH；碰撞/静态遮挡只查询 current、同层直接相邻
    // 房间和 verticalLinks 的另一侧。动态碰撞体仍由 Stage3D 全局处理。
    void updateCollisionRooms(const QString &currentRoomId);
    QStringList collisionRoomIds() const { return m_collisionRoomIds; }

    // 楼梯挡板等无动画 blocker。隐藏/启用不会删除对象，之后可以恢复。
    bool setBlockerEnabled(const QString &roomId, const QString &marker, bool enabled);
    void syncStairBlockers();

    // 双套烘焙房间的电光（*_lit 贴图）。没有登记材质对的房间返回 false。
    bool setRoomPowered(const QString &roomId, bool powered);
    bool roomPowered(const QString &roomId) const;

    struct BlockerState
    {
        QString room;
        QString marker;
        bool enabled = true;
    };
    QList<BlockerState> blockerStates() const;

    // 读档后按 WorldState 事实回填交互目标状态（拾取是否已取、剧情是否已触发），
    // 并同步世界 sprite 可见性。
    void applyInteractionFacts(const WorldState &world);

    // 转动魔方：building.json 的 floorRotation 把这些楼层挂在同一个父节点上，
    // 整体绕楼层块的中心转 180°。旋转是瞬时的，碰撞体和 BVH 立刻重建。
    bool floorsRotated() const { return m_floorsRotated; }
    bool eastPassageOpen() const;
    bool levelRotates(int level) const;
    void setFloorsRotated(bool rotated);
    // 世界空间里的旋转增量：旧世界坐标乘上它就是旋转后的坐标。
    const Transform &floorsRotationWorldDelta() const { return m_floorWorldDelta; }

    // 带 enableEvent / disableEvent 的垂直连接当前是否参与渲染/碰撞集合。
    bool linkActive(const VerticalLinkDef &link) const;

private:
    const ItemDatabase *m_itemDb = nullptr;
    WorldState *m_worldState = nullptr;

    struct BuildingLoad;
    std::unique_ptr<BuildingLoad> m_load;
    Room *loadRoomScene(const RoomDef &def, const QList<ObjPart> &parts);
    void placeRooms();
    void finishBuilding();
    void createRoomObjects(Room *room);
    void attachDoorSprites(Room *room, const RoomMarker &marker, Door *door);
    // adjustSprites=false 用于重建机关：spriteSize/spriteOffset 已在初次加载时
    // 应用过，重复叠加会把精灵推进模型里（offsetSpriteQuad 是增量的）。
    void createPuzzles(bool adjustSprites);
    void createBlocker(Room *room, const RoomMarker &marker,
                       const BlockerDef &def);
    InteractTarget &ensureInteractTarget(Room *room, const QString &id);
    bool computeBounds(Room *room);
    void buildRenderGraph();
    QSet<QString> reachableRenderRooms(const QString &start) const;
    QSet<QString> boundaryRoomsFor(const QSet<QString> &submitted) const;
    void syncTextureStreaming(bool syncCurrentRoom);
    void rebuildStaticBVH(Room *room);
    void setupFloorRotation(const Vec3 &cellSize, const int *anchorCell,
                            const Vec3 &anchorMin);
    void bindConnections();
    void bindLinkEvents();
    void resetVerticalLinks();
    void refreshRoomSets();

    struct BlockerRuntime {
        Room *room = nullptr;
        QString marker;
        GameObject *root = nullptr;
        MeshActor *actor = nullptr;
        int colliderId = -1;
        Vec3 halfSize;
        bool enabled = true;
    };

    Stage3D *m_stage;
    BuildingDef m_def;
    QString m_dir;
    GameObject *m_buildingRoot = nullptr;
    GameObject *m_floorRoot = nullptr;
    Transform m_floorRotation;
    Transform m_floorWorldDelta;
    bool m_floorsRotated = false;
    QHash<QString, Room*> m_rooms;
    QList<Room*> m_roomOrder;
    struct RenderLink {
        QString to;
        Door *door = nullptr;
        int stairIndex = -1;
    };
    QHash<QString, QList<RenderLink>> m_renderGraph;
    bool m_renderRoomsDirty = true;
    QString m_renderRoomId;
    QStringList m_renderRoomIds;
    QSet<QString> m_prefetchRooms;
    QString m_collisionRoomId;
    QStringList m_collisionRoomIds;
    QElapsedTimer m_streamClock;
    QHash<QString, qint64> m_roomLastVisibleMs;
    qint64 m_lastStreamTickMs = 0;
    DoorSystem m_doorSystem;
    GameEvents m_events;
    DynamicCodeRegistry m_dynamicCodes;
    QList<InteractTarget> m_interactables;
    QList<BlockerRuntime> m_blockers;
    QHash<QString, RoomLighting*> m_roomLighting;
    QSet<QString> m_inactiveLinks;
    QList<Puzzle*> m_puzzles;
};

#endif // ROOMMANAGER_H
