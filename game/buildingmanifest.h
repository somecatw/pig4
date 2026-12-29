#ifndef BUILDINGMANIFEST_H
#define BUILDINGMANIFEST_H

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>
#include <QList>

// 房间在建筑 grid 中的单元：col 沿 +X，row 沿 +Z，floor 沿 +Y。
// 房间的本地 AABB 会在加载后自动归一化到 cell 的 min 角，
// 所以这里不需要手写 room position；异形房间以后再特判。
struct RoomDef
{
    QString id;
    QString label;
    QString scene;
    QString markers;
    int cell[3] = {0, 0, 0};
    // 房间在 grid 中占用的单元数（col / row / 高度）。普通房间为 1×1×1；
    // 泳池这类异形房间用它参与邻接和 cellSize 计算，避免把自己的大 AABB
    // 算成整栋楼的基础格尺寸。
    float span[3] = {1.0f, 1.0f, 1.0f};
    float yaw = 0.0f; // degrees，当前默认 0
    bool flashlightOnly = false;
};

// 房间顶栏和地图 tooltip 共用的名字。label 为空时从 id 数字推导，
// 例如 room_301 -> “三楼·301房”。
QString roomDisplayLabel(const RoomDef &def);

// 窗户两侧各有一个落点/看向点，坐标使用该房间模型自身的 OBJ 源坐标。
// 同一扇窗可以从任一侧翻到另一侧，动画路径为 当前相机 -> 本侧 end -> 对侧 end。
struct PortalEnd
{
    bool valid = false;
    float pos[3] = {0.0f, 0.0f, 0.0f};
    float lookAt[3] = {0.0f, 0.0f, 0.0f};
};

struct PortalDef
{
    QString id;
    QString fromRoom;   // marker 所在房间
    QString marker;
    QString toRoom;
    QString kind;
    QHash<QString, PortalEnd> ends; // room id -> 该侧落点

    bool hasEnd(const QString &room) const
    {
        const auto it = ends.constFind(room);
        return it != ends.constEnd() && it.value().valid;
    }
};

// 楼梯/楼板开口等非 grid 直线关系的上下房间连接。
// 楼梯对齐时参与碰撞和边界提交，实际有挡板时不穿过该边扩展房间渲染集。
// 带开关事件的连接默认不通，初始对齐的楼梯可指定 initiallyActive。
struct VerticalLinkDef
{
    QString lower;
    QString upper;
    QString lowerBlocker;
    QString upperBlocker;
    QString enableEvent;
    QString disableEvent;
    bool initiallyActive = false;
};

// 门/窗锁配置放在 building.json，而不是每次重新导出的 markers JSON。
struct LockDef
{
    QString room;
    QString marker;
    QString type;   // "key" / "event"。仅配置 directRoom 时初始不锁，由剧情反锁。
    QString id;     // key_8 / silver_key；event 锁可留空
    QString label;  // 提示里显示的名字
    // 可选：只有站在这个房间里时，才能从“这一侧”直接打开反锁。
    // 其他房间仍然只显示普通钥匙提示。
    QString directRoom;
    // 可选：单向门允许打开的一侧房间；通过后自动关门，另一侧无法打开。
    QString oneWayRoom;
};

// 无动画阻挡物：楼梯挡板等。用 marker 的位置/朝向生成一个木色长方体，
// 只做渲染和动态 OBB 碰撞；没有门/开锁/动画逻辑，之后可由剧情整体启用/禁用。
struct BlockerDef
{
    QString room;
    QString marker;
    QColor color = QColor(0x8a, 0x5a, 0x32);
    float depth = 0.0f; // <=0 时使用 marker thickness
};

// 门的剧情/交互状态。state 2 之后的交互优先使用这里配置的 prompt/notice，
// 而不是普通钥匙锁逻辑；action 支持 none/unlock/lock/open/close/toggle。
struct DoorStateDef
{
    QString room;
    QString marker;
    QString fromRoom; // 非空时只覆盖这一侧的交互，另一侧沿用普通锁。
    int state = 0;
    QString prompt;
    QString notice;
    QString action = QStringLiteral("none");
};

// 事件到门/挡板动作的连接表。加载时由 RoomManager 分发：目标在 blockers 里的
// 走 setBlockerEnabled（action 只支持 enable / disable），其余交给 DoorSystem。
struct ConnectionDef
{
    QString event;   // 例如 puzzle_303.solved
    QString room;
    QString marker;
    QString action;  // 门：unlock / lock / open / close / toggle；挡板：enable / disable
};

// 通用 3D 交互物：通常是房间模型里的 HOT/TRIG 热区（钟表、假门等）。
// prompt 是准星提示（代码自动加 "[F] " 前缀），notice 是按 F 后底部显示的文本。
struct InteractionDef
{
    QString room;
    QString marker;
    QString prompt;
    QString notice;
    // 可选：<plotId>[:<moduleName>]，按 F 时播放，可替代 notice。
    QString story;
};

// 事件/房间到 JSON 剧情的连接表。例如 hexagram.board.opened -> Change:board。
// room 非空时走房间条件检查；when 是结构化 predicate（all/any/not + 叶子）。
// once 的"已触发"记录在 WorldState 事实里（trigger.<id>）。
struct StoryTriggerDef
{
    QString id;
    QString event;
    QString story;
    QString room;
    QString visibleMarker; // 指定时，玩家在本房间看见该贴图才触发。
    QJsonValue when;
    bool once = true;
};

// 程序化文字贴图：PH_SPR marker 没有导出 PNG 时，按参数画一张文字卡。
struct TextSpriteDef
{
    QString room;
    QString marker;
    QString text;
    QString fontFamily = QStringLiteral("Consolas");
    int pixelSize = 44;
    QColor color = QColor(43, 38, 32);
    QColor background = QColor(239, 231, 214);
    int width = 1024;
    int height = 256;
    int rotate = 0;   // 文字卡整体旋转角度，用于适配横向/纵向桌面 marker
    bool interactive = false;
    QString prompt;
    QString notice;
};

// 通用拾取配置：把 marker 绑到 inventory item。表现信息由道具库按 id 提供。
struct PickupDef
{
    QString room;
    QString marker;
    QString item;
    QString requiresFact;
    bool alignToSurface = false;
};

// Puzzle 挂载信息：只描述场景定位、机关类型和可选的原始 JSON 参数。
// 交互提示、事件、道具规则和状态全部由具体 Puzzle 子类自己维护。
struct PuzzleDef
{
    QString room;
    QString marker;
    QString kind;
    // PH marker 只代表位置，尺寸不一定等于实际道具。spriteSize 用房间源
    // 单位覆盖世界 sprite 的宽/高（任一轴 <=0 保持原值）；spriteOffset
    // 是相对 marker 的源坐标偏移，用来把 sprite 对到实际模型表面。
    float spriteSize[2] = {0.0f, 0.0f};
    float spriteOffset[3] = {0.0f, 0.0f, 0.0f};
    QJsonObject config;
    QString assetDir; // building.json 所在目录，供机关加载附属模型。
};

// 楼层整体旋转（转动魔方机关）。RoomManager 监听 turnEvent / resetEvent，
// 把 floors 里的楼层（RoomDef::cell[2]）挂到同一个父节点上整体转 180°。
struct FloorRotationDef
{
    QString turnEvent;
    QString resetEvent;
    QList<int> floors;

    bool isValid() const
    {
        return !turnEvent.isEmpty() && !resetEvent.isEmpty() && !floors.isEmpty();
    }
};

// 电梯总控：收到 disableEvents 里的事件后停用，收到 enableEvents 后恢复。
struct ElevatorDef
{
    QStringList disableEvents;
    QStringList enableEvents;
    QString disabledNotice = QStringLiteral("电梯暂时无法使用。");
};

struct BuildingDef
{
    QString building;
    float scale = 28.0f;
    bool flipX = true;
    float floorOffsetY = -2.3328f;
    QString anchorRoom;
    QList<RoomDef> rooms;
    QList<VerticalLinkDef> verticalLinks;
    QList<PortalDef> portals;
    QList<LockDef> locks;
    QList<DoorStateDef> doorStates;
    QList<ConnectionDef> connections;
    QList<StoryTriggerDef> storyTriggers;
    QList<InteractionDef> interactions;
    QList<TextSpriteDef> textSprites;
    QList<PickupDef> pickups;
    QList<BlockerDef> blockers;
    QList<PuzzleDef> puzzles;
    FloorRotationDef floorRotation;
    ElevatorDef elevator;
};

class BuildingManifest
{
public:
    static BuildingDef load(const QString &path);
};

#endif // BUILDINGMANIFEST_H
