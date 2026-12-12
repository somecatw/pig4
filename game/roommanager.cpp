#include "roommanager.h"
#include "clockart.h"
#include "item.h"
#include "itemdb.h"
#include "worldstate.h"
#include "itemicons.h"
#include "roommanifest.h"
#include "textart.h"
#include "door.h"
#include "puzzle.h"
#include "roomlighting.h"
#include "stage3d.h"
#include "texturestreamer.h"
#include "assetmanager.h"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QTransform>
#include <algorithm>
#include <cmath>

using namespace std;

static Vec3 rotateY(const Vec3 &v, float rad)
{
    const float c = std::cos(rad), s = std::sin(rad);
    return {v.x * c - v.z * s, v.y, v.x * s + v.z * c};
}

static bool objectLocalBounds(const GameObject *obj, Vec3 &lo, Vec3 &hi)
{
    bool any = false;
    obj->forEach([&](const MeshActor *a) {
        for (const Vertex &v : a->mesh.vertices) {
            if (!any) { lo = hi = v.pos; any = true; }
            lo.x = std::min(lo.x, v.pos.x);
            lo.y = std::min(lo.y, v.pos.y);
            lo.z = std::min(lo.z, v.pos.z);
            hi.x = std::max(hi.x, v.pos.x);
            hi.y = std::max(hi.y, v.pos.y);
            hi.z = std::max(hi.z, v.pos.z);
        }
    });
    return any;
}

// 普通 1×1×1 房间负责定义基础 grid 尺寸；异形房间只按自己的 span 占格。
static bool roomIsRegularCell(const RoomDef &def)
{
    return std::abs(def.span[0] - 1.0f) < 1e-4f
        && std::abs(def.span[1] - 1.0f) < 1e-4f
        && std::abs(def.span[2] - 1.0f) < 1e-4f;
}

// 房间在 col/row 方向实际覆盖的 cell 范围（右开区间）。高度 span 只用于
// 基础格尺寸/调试，不产生额外的楼层占格。
static void roomCellRange(const RoomDef &def,
                          int &col0, int &col1, int &row0, int &row1)
{
    col0 = def.cell[0];
    row0 = def.cell[1];
    col1 = col0 + std::max(1, int(std::ceil(def.span[0])));
    row1 = row0 + std::max(1, int(std::ceil(def.span[1])));
}

static bool roomsShareRowOrCol(const RoomDef &a, const RoomDef &b)
{
    int ac0, ac1, ar0, ar1, bc0, bc1, br0, br1;
    roomCellRange(a, ac0, ac1, ar0, ar1);
    roomCellRange(b, bc0, bc1, br0, br1);
    return (ac0 < bc1 && bc0 < ac1) || (ar0 < br1 && br0 < ar1);
}

static bool roomCellsManhattanAdjacent(const RoomDef &a, const RoomDef &b)
{
    int ac0, ac1, ar0, ar1, bc0, bc1, br0, br1;
    roomCellRange(a, ac0, ac1, ar0, ar1);
    roomCellRange(b, bc0, bc1, br0, br1);
    for (int ac = ac0; ac < ac1; ++ac)
        for (int ar = ar0; ar < ar1; ++ar)
            for (int bc = bc0; bc < bc1; ++bc)
                for (int br = br0; br < br1; ++br)
                    if (std::abs(ac - bc) + std::abs(ar - br) == 1)
                        return true;
    return false;
}

static const ClockDef *findClock(const BuildingDef &building, const QString &roomId,
                                 const QString &marker)
{
    for (const ClockDef &clock : building.clocks) {
        if (clock.room == roomId && clock.marker == marker)
            return &clock;
    }
    return nullptr;
}

static const TextSpriteDef *findTextSprite(const BuildingDef &building,
                                           const QString &roomId,
                                           const QString &marker)
{
    for (const TextSpriteDef &sprite : building.textSprites) {
        if (sprite.room == roomId && sprite.marker == marker)
            return &sprite;
    }
    return nullptr;
}

static const PuzzleDef *findPuzzle(const BuildingDef &building,
                                   const QString &roomId,
                                   const QString &marker)
{
    for (const PuzzleDef &puzzle : building.puzzles) {
        if (puzzle.room == roomId && puzzle.marker == marker)
            return &puzzle;
    }
    return nullptr;
}

static const PickupDef *findPickup(const BuildingDef &building,
                                   const QString &roomId,
                                   const QString &marker)
{
    for (const PickupDef &pickup : building.pickups) {
        if (pickup.room == roomId && pickup.marker == marker)
            return &pickup;
    }
    return nullptr;
}

static const BlockerDef *findBlocker(const BuildingDef &building,
                                     const QString &roomId,
                                     const QString &marker)
{
    for (const BlockerDef &blocker : building.blockers) {
        if (blocker.room == roomId && blocker.marker == marker)
            return &blocker;
    }
    return nullptr;
}

static QString linkKey(const VerticalLinkDef &link)
{
    return link.lower + QLatin1Char('|') + link.upper;
}

// 沿 dir 向房间几何打一条短射线，返回最近交点距离（source 空间）。
// 用来判断 sprite 贴墙的一侧：房间 AABB 中心可能落在隔墙另一侧（L 形
// 走廊等），只看中心会把 sprite 翻进墙里。
static float castRoomRay(const Room *room, const Vec3 &origin, const Vec3 &dir,
                         float maxDist)
{
    float nearest = maxDist;
    if (room == nullptr || room->sceneRoot == nullptr)
        return nearest;

    room->sceneRoot->forEach([&](const MeshActor *actor) {
        const Mesh &mesh = actor->mesh;
        for (const Triangle &tri : mesh.triangles) {
            const Vec3 &v0 = mesh.vertices[tri.vid[0]].pos;
            const Vec3 &v1 = mesh.vertices[tri.vid[1]].pos;
            const Vec3 &v2 = mesh.vertices[tri.vid[2]].pos;
            const Vec3 e1 = v1 - v0;
            const Vec3 e2 = v2 - v0;
            const Vec3 p = dir.cross(e2);
            const float det = e1.dot(p);
            if (std::abs(det) < 1e-6f)
                continue;
            const float invDet = 1.0f / det;
            const Vec3 tvec = origin - v0;
            const float u = tvec.dot(p) * invDet;
            if (u < 0.0f || u > 1.0f)
                continue;
            const Vec3 q = tvec.cross(e1);
            const float v = dir.dot(q) * invDet;
            if (v < 0.0f || u + v > 1.0f)
                continue;
            const float t = e2.dot(q) * invDet;
            if (t > 1e-4f && t < nearest)
                nearest = t;
        }
    });
    return nearest;
}

// SPR：生成 alpha-test 贴图四边形，位置/朝向来自 marker。
static MeshActor *createSpriteActor(Room *room, const RoomMarker &m,
                                    const QString &roomDir, float scale,
                                    Stage3D *stage, const Vec3 &roomCenter,
                                    const BuildingDef &building,
                                    const ItemDatabase *itemDb)
{
    QString texturePath = m.texture.isEmpty() ? QString()
                                              : QDir(roomDir).absoluteFilePath(m.texture);
    QImage img(texturePath);
    if (img.isNull() && !m.id.isEmpty()) {
        texturePath = QDir(roomDir).absoluteFilePath("sprites/" + m.id + ".png");
        img = QImage(texturePath);
    }
    if (img.isNull()) {
        // 没有导出 PNG 的机关由各自模块提供初始贴图。
        if (const PuzzleDef *puzzle = findPuzzle(building, room->def.id, m.id))
            img = initialPuzzleSpriteImage(*puzzle);
    }
    if (img.isNull()) {
        // 大堂钟表按 building.json 的 clocks 参数现场绘制。
        if (const ClockDef *clock = findClock(building, room->def.id, m.id))
            img = ClockArt::clockFace(clock->hour, clock->minute);
    }
    if (img.isNull()) {
        // 桌面文字提示等没有导出 PNG 的 SPR。
        if (const TextSpriteDef *sprite = findTextSprite(building, room->def.id, m.id)) {
            img = TextArt::textCard(sprite->text, sprite->fontFamily,
                                    sprite->pixelSize, sprite->color,
                                    sprite->background, sprite->width, sprite->height);
            if (sprite->rotate != 0)
                img = img.transformed(QTransform().rotate(sprite->rotate));
        }
    }
    if (img.isNull()) {
        // Generic generated pickup sprite: lets a marker like PH_SPR_key3 use
        // the same icon factory as the inventory without exporting a PNG.
        if (const PickupDef *pickup = findPickup(building, room->def.id, m.id)) {
            if (itemDb != nullptr) {
                if (const Item *item = itemDb->item(pickup->item))
                    img = item->icon();
            }
        }
    }
    if (img.isNull()) {
        // 贴图还没导出的 SPR 先隐藏：不生成网格、不创建交互目标。
        // 已实现的系统（电梯面板、召梯键、粉色槽、字母密码器）在上面都有
        // 程序化 fallback。
        qInfo() << "hidden sprite (texture missing):" << m.name << m.texture;
        return nullptr;
    }

    // Sprite quads are alpha-tested; keep the base mip's alpha channel.
    const int materialID = assetManager.addMaterial(img, true);
    if (materialID < 0) return nullptr;

    float w = m.width > 1e-5f ? m.width : m.height;
    float h = m.height > 1e-5f ? m.height : m.width;
    if (w <= 1e-5f || h <= 1e-5f) {
        qWarning() << "sprite marker has no size:" << m.name;
        return nullptr;
    }
    // 保持道具图原始宽高比，避免原版竖版钥匙被标记框拉扁。
    if (img.height() > 0) {
        const float aspect = float(img.width()) / float(img.height());
        if (w / h > aspect)
            w = h * aspect;
        else
            h = w / aspect;
    }

    Mesh mesh;
    mesh.materialID = ushort(materialID);
    mesh.vertices = {
        {{-0.5f * w, -0.5f * h, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{ 0.5f * w, -0.5f * h, 0.0f}, {1.0f, 1.0f, 0.0f}},
        {{ 0.5f * w,  0.5f * h, 0.0f}, {1.0f, 0.0f, 0.0f}},
        {{-0.5f * w,  0.5f * h, 0.0f}, {0.0f, 0.0f, 0.0f}},
    };
    auto addTriangle = [&](uint a, uint b, uint c) {
        Triangle t;
        t.vid[0] = a;
        t.vid[1] = b;
        t.vid[2] = c;
        t.materialID = ushort(materialID);
        mesh.triangles.push_back(t);
    };
    addTriangle(0, 1, 2);
    addTriangle(0, 2, 3);

    const int meshID = stage->addRuntimeMesh(mesh);

    Vec3 basisX = m.basisX;
    Vec3 basisY = m.basisY;
    Vec3 basisZ = m.basisZ;
    // 朝向必须朝开阔的一侧。marker 贴墙时，沿 ±basisZ 各打一条短射线：
    // 近的一侧是墙，远的一侧才是房间。
    constexpr float probeDist = 2.5f;
    const float openPlus = castRoomRay(room, m.position, basisZ, probeDist);
    const float openMinus = castRoomRay(room, m.position, -basisZ, probeDist);
    const bool hasWallSide = std::abs(openPlus - openMinus) > 1e-3f;
    bool flip = openPlus < openMinus - 1e-3f;
    if (!hasWallSide) {
        // 两侧都开阔（或都顶死）时退回房间 AABB 中心的旧启发式。
        flip = (roomCenter - m.position).dot(basisZ) < 0.0f;
    }
    if (flip) {
        basisX = -basisX;
        basisZ = -basisZ;
    }

    // Puzzle view 是贴在墙上的操作面板：不按 marker 的 thickness 推出来，
    // 而是沿朝墙方向打射线，落到墙面后只往外抬一个很小的距离。这样面板
    // 不会悬在墙前，也不会和墙共面导致 z-fighting。其他 sprite（道具、纸张、
    // 时钟、文字卡等）继续沿用原来的 thickness 偏移。
    const bool puzzleView =
        findPuzzle(building, room->def.id, m.id) != nullptr;
    float puzzleWallDist = probeDist;
    if (puzzleView)
        puzzleWallDist = castRoomRay(room, m.position, -basisZ, probeDist);
    const bool snapPuzzleToWall =
        puzzleView && puzzleWallDist < probeDist - 1e-3f;

    MeshActor *actor = new MeshActor(meshID, false, room);

    actor->setScale(scale);
    Transform t;
    if (snapPuzzleToWall) {
        // 0.05 个模型源单位 ≈ scale=28 时的 1.4 世界单位，足够脱离墙面
        // 的深度精度，又不会在视觉上离开墙面。
        constexpr float puzzleWallOffset = 0.05f;
        const Vec3 wallPoint = m.position - basisZ * puzzleWallDist;
        t.translation = (wallPoint + basisZ * puzzleWallOffset) * scale;
    } else {
        // Box marker 的 position 在体积中心；道具卡要贴在朝向房间的那一面，
        // 否则会有一半埋在墙/洗手台里，被深度测试切掉。
        const float surfaceOffset = 0.5f * std::max(m.thickness, 0.0f) * scale;
        t.translation = m.position * scale + basisZ * surfaceOffset;
    }
    t.rotation = Mat3(basisX, basisY, basisZ);
    actor->setTransform(t);
    actor->shaderConfigOverride =  ShaderConfig::UseAlphaBitmap
                                   | ShaderConfig::DisableBackCulling;
                                // | ShaderConfig::DisableMipmap

    return actor;
}

// PH marker 的 size 只是占位；按配置把 sprite 四边形缩放到实际道具尺寸。
// 同时更新 assetManager 的渲染网格和 actor 自己的射线检测网格。
static void resizeSpriteQuad(Stage3D *stage, MeshActor *sprite,
                             float width, float height)
{
    if (sprite == nullptr || sprite->meshID < 0)
        return;

    Mesh updated = sprite->mesh;
    if (updated.vertices.empty())
        return;
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (const Vertex &v : updated.vertices) {
        minX = std::min(minX, v.pos.x);
        maxX = std::max(maxX, v.pos.x);
        minY = std::min(minY, v.pos.y);
        maxY = std::max(maxY, v.pos.y);
    }
    const float sx = (width > 0.0f && maxX > minX)
        ? width / (maxX - minX) : 1.0f;
    const float sy = (height > 0.0f && maxY > minY)
        ? height / (maxY - minY) : 1.0f;
    for (Vertex &v : updated.vertices) {
        v.pos.x *= sx;
        v.pos.y *= sy;
    }
    sprite->setMesh(updated);

    if (stage != nullptr) {
        stage->updateRuntimeMesh(sprite->meshID, updated);
    } else {
        auto &meshes = assetManager.getMeshes();
        if (sprite->meshID < int(meshes.size()))
            meshes[sprite->meshID] = updated;
    }
}

static void offsetSpriteQuad(MeshActor *sprite, const float offset[3], float scale)
{
    if (sprite == nullptr)
        return;
    Transform t = sprite->getTransform();
    t.translation += Vec3{offset[0], offset[1], offset[2]} * scale;
    sprite->setTransform(t);
}

struct DoorAssetCacheEntry {
    QList<uint> meshIDs;
};
static QHash<QString, DoorAssetCacheEntry> g_doorAssetCache;

static QList<uint> doorAssetMeshIDs(const QString &assetPath, Stage3D *stage)
{
    QString key = QFileInfo(assetPath).canonicalFilePath();
    if (key.isEmpty()) key = QFileInfo(assetPath).absoluteFilePath();
    auto it = g_doorAssetCache.constFind(key);
    if (it != g_doorAssetCache.constEnd()) return it.value().meshIDs;

    GameObject *tmpl = stage->loadObj(assetPath, false);
    if (tmpl == nullptr) return {};
    QList<uint> ids = tmpl->forEach([](const MeshActor *a) { return a->meshID; });
    delete tmpl;

    DoorAssetCacheEntry entry;
    entry.meshIDs = ids;
    g_doorAssetCache.insert(key, entry);
    return ids;
}

// 电梯门占位：灰色长方体，沿 marker 的 basisX 方向平移打开。
static Mesh grayDoorBox(float width, float height, float thickness, ushort materialID)
{
    Mesh mesh;
    mesh.materialID = materialID;

    const float x = width * 0.5f;
    const float y = height * 0.5f;
    const float z = thickness * 0.5f;
    mesh.vertices = {
        {{-x, -y, -z}, {0, 0, 0}}, {{ x, -y, -z}, {0, 0, 0}},
        {{ x,  y, -z}, {0, 0, 0}}, {{-x,  y, -z}, {0, 0, 0}},
        {{-x, -y,  z}, {0, 0, 0}}, {{ x, -y,  z}, {0, 0, 0}},
        {{ x,  y,  z}, {0, 0, 0}}, {{-x,  y,  z}, {0, 0, 0}},
    };
    const uint faces[6][4] = {
        {0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4},
        {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7},
    };
    for (const auto &f : faces) {
        Triangle a;
        a.vid[0] = f[0]; a.vid[1] = f[1]; a.vid[2] = f[2];
        a.materialID = materialID;
        Triangle b;
        b.vid[0] = f[0]; b.vid[1] = f[2]; b.vid[2] = f[3];
        b.materialID = materialID;
        mesh.triangles.push_back(a);
        mesh.triangles.push_back(b);
    }
    return mesh;
}

static Door *createSlidingDoorFromMarker(Room *room, const RoomMarker &m,
                                         float scale, Stage3D *stage)
{
    const float width = m.width > 1e-5f ? m.width : 15.0f;
    const float height = m.height > 1e-5f ? m.height : 30.0f;
    const float thickness = m.thickness > 1e-5f ? m.thickness : 2.0f;

    static int materialID = -1;
    if (materialID < 0) {
        QImage gray(4, 4, QImage::Format_ARGB32);
        gray.fill(QColor(0x7d, 0x80, 0x84));
        materialID = assetManager.addMaterial(gray);
    }
    if (materialID < 0)
        return nullptr;

    const int meshID = stage->addRuntimeMesh(
        grayDoorBox(width, height, thickness, ushort(materialID)));

    Door *door = new Door(room);
    door->setKind(DoorKind::Door);
    door->setIdentity(room->def.id, m.id);
    // 电梯门：任何开门动作（召梯键、面板、玩家按 F）都停 5 秒后自动关。
    door->setOpenDuration(5.0f);

    const Mat3 basis(m.basisX, m.basisY, m.basisZ);
    const Vec3 closed = m.position * scale;
    // 西侧滑开：沿门宽方向（basisX）平移一个门宽。
    const Vec3 open = closed + m.basisX * (width * scale);
    door->setSlide(closed, open, basis);

    auto *actor = new MeshActor(meshID, false, door);
    actor->setScale(scale);
    actor->setTransform(Transform());
    actor->shaderConfigOverride = ShaderConfig::DisableLightModel
                                | ShaderConfig::DisableBackCulling;

    const Transform roomWorld = room->getGlobalTransform();
    const Transform colliderLocal{m.position * scale, basis};
    door->setColliderLocal(colliderLocal);
    door->setColliderVolume(colliderLocal * roomWorld, {
        0.5f * width * scale,
        0.5f * height * scale,
        0.5f * std::max(thickness, 0.2f) * scale,
    });
    return door;
}

// DOOR/WIN：全局样式资产按规范本地坐标系建模（X 宽 / Y 高 / Z 厚）。
static Door *createDoorFromMarker(Room *room, const RoomMarker &m,
                                  const QString &roomDir, float scale,
                                  Stage3D *stage, const Vec3 &roomCenter)
{
    if (m.asset.isEmpty()) {
        qWarning() << "door marker has no asset:" << m.name;
        return nullptr;
    }
    const QString assetPath = QDir::cleanPath(QDir(roomDir).absoluteFilePath(m.asset));
    const QList<uint> meshIDs = doorAssetMeshIDs(assetPath, stage);
    if (meshIDs.isEmpty()) {
        qWarning() << "door load failed:" << assetPath;
        return nullptr;
    }

    GameObject *doorMesh = new GameObject();
    for (uint meshID : meshIDs)
        new MeshActor(meshID, false, doorMesh);

    bool any = false;
    float minX = 1e9f, maxX = -1e9f;
    float minY = 1e9f, maxY = -1e9f;
    float minZ = 1e9f, maxZ = -1e9f;
    double sumX = 0.0;
    int vertexCount = 0;
    for (uint meshID : meshIDs) {
        const Mesh &mesh = assetManager.getMeshes().at(meshID);
        for (const Vertex &v : mesh.vertices) {
            const float px = v.pos.x;
            const float py = v.pos.y;
            const float pz = v.pos.z;
            if (!any) {
                minX = maxX = px;
                minY = maxY = py;
                minZ = maxZ = pz;
                any = true;
            }
            minX = std::min(minX, px); maxX = std::max(maxX, px);
            minY = std::min(minY, py); maxY = std::max(maxY, py);
            minZ = std::min(minZ, pz); maxZ = std::max(maxZ, pz);
            sumX += px;
            ++vertexCount;
        }
    }
    if (!any) {
        qWarning() << "door asset has no vertices:" << assetPath;
        delete doorMesh;
        return nullptr;
    }

    // 不再依赖 marker 的 L/R：门板左右对称，只有把手会多出一坨几何。
    // 顶点均值偏向把手一侧，因此另一边就是门轴。
    const float centerX = 0.5f * (minX + maxX);
    const float meanX = vertexCount > 0
        ? float(sumX / double(vertexCount)) : centerX;
    const bool rightHinge = meanX < centerX;
    qDebug() << "door hinge from centroid:" << QFileInfo(assetPath).fileName()
             << "meanX" << meanX << "centerX" << centerX
             << "hinge" << (rightHinge ? "right" : "left");

    const Vec3 assetHinge = {rightHinge ? maxX : minX,
                             minY,
                             0.5f * (minZ + maxZ)};
    const float leafWidth = m.width > 1e-5f ? m.width : (maxX - minX);
    const float leafHeight = m.height > 1e-5f ? m.height : (maxY - minY);
    const Vec3 markerHinge = m.position
                           + m.basisX * ((rightHinge ? 0.5f : -0.5f) * leafWidth)
                           + m.basisY * (-0.5f * leafHeight);

    const Vec3 inward = roomCenter - markerHinge;
    const Vec3 leafArm = m.position - markerHinge;
    const float openSign = rotateY(leafArm, 0.2f).dot(inward) >=
                           rotateY(leafArm, -0.2f).dot(inward) ? 1.0f : -1.0f;
    const float openAngle = std::max(std::abs(m.openAngle), 0.2f) * openSign;

    Door *door = new Door(room);
    door->setKind(m.type == "WIN" ? DoorKind::Window : DoorKind::Door);
    door->setIdentity(room->def.id, m.id);
    door->setHinge(markerHinge * scale, 0.0f, openAngle, 0.0f);

    const Mat3 basis(m.basisX, m.basisY, m.basisZ);
    const Transform toHinge = Transform::translate(-assetHinge * scale)
                            * Transform{{0.0f, 0.0f, 0.0f}, basis};
    doorMesh->setParent(door);
    doorMesh->forEach([&](MeshActor *a) {
        a->setScale(scale);
        a->setTransform(toHinge);
        a->shaderConfigOverride = ShaderConfig::DisableLightModel;
    });

    // 碰撞体固定在墙上的开口位置：门打开时禁用，窗户始终启用。
    const Transform roomWorld = room->getGlobalTransform();
    const Transform colliderLocal{m.position * scale, basis};
    const Vec3 half = {
        0.5f * leafWidth * scale,
        0.5f * leafHeight * scale,
        0.5f * std::max(m.thickness, 0.2f) * scale,
    };
    door->setColliderLocal(colliderLocal);
    door->setColliderVolume(colliderLocal * roomWorld, half);
    return door;
}

RoomManager::RoomManager(Stage3D *stage)
    : m_stage(stage)
    , m_doorSystem(stage)
{
}

RoomManager::~RoomManager()
{
    // Room 销毁后它持有的 BVH 指针会失效。
    if (m_stage != nullptr)
        m_stage->setActiveStaticCollisionTrees({});
    qDeleteAll(m_puzzles);
    m_puzzles.clear();
    qDeleteAll(m_roomLighting);
    m_roomLighting.clear();
    if (m_buildingRoot != nullptr) {
        delete m_buildingRoot;
        m_buildingRoot = nullptr;
    }
}

Room *RoomManager::room(const QString &id) const
{
    return m_rooms.value(id, nullptr);
}

const PortalDef *RoomManager::portalFor(const Room *room, const QString &marker) const
{
    if (room == nullptr) return nullptr;
    for (const PortalDef &portal : m_def.portals) {
        if (portal.fromRoom == room->def.id && portal.marker == marker)
            return &portal;
    }
    return nullptr;
}

Vec3 RoomManager::roomSourceToWorld(const Room *room, const Vec3 &sourcePos) const
{
    if (room == nullptr) return sourcePos;
    const Transform world = room->getGlobalTransform();
    return (sourcePos * m_def.scale) * world.rotation + world.translation;
}

Room *RoomManager::roomAt(const Vec3 &worldPos) const
{
    for (Room *room : m_roomOrder) {
        const Transform inv = room->getGlobalTransform().inverseTransform();
        const Vec3 local = (worldPos * inv.rotation + inv.translation) / m_def.scale;
        if (local.x >= room->localMin.x && local.x <= room->localMax.x &&
            local.y >= room->localMin.y && local.y <= room->localMax.y &&
            local.z >= room->localMin.z && local.z <= room->localMax.z)
            return room;
    }
    return nullptr;
}

void RoomManager::updateRenderRooms(const QString &currentRoomId)
{
    if (m_renderRoomId == currentRoomId)
        return;
    m_renderRoomId = currentRoomId;

    Room *current = room(currentRoomId);
    if (current == nullptr) {
        // 不在任何房间时不裁掉房间，避免相机越界/调试时黑屏。
        m_renderRoomIds.clear();
        for (Room *room : m_roomOrder) {
            room->setRenderVisible(true);
            m_renderRoomIds.push_back(room->def.id);
        }
        qWarning() << "render room fallback: current room not found:"
                   << currentRoomId;
        return;
    }

    QSet<QString> visible;
    visible.insert(current->def.id);
    const RoomDef &currentDef = current->def;
    for (Room *room : m_roomOrder) {
        if (room == current)
            continue;
        if (room->def.cell[2] != currentDef.cell[2])
            continue;
        if (roomsShareRowOrCol(room->def, currentDef))
            visible.insert(room->def.id);
    }

    for (const VerticalLinkDef &link : m_def.verticalLinks) {
        if (!linkActive(link))
            continue;
        if (link.lower == current->def.id)
            visible.insert(link.upper);
        else if (link.upper == current->def.id)
            visible.insert(link.lower);
    }

    m_renderRoomIds.clear();
    for (Room *room : m_roomOrder) {
        const bool enabled = visible.contains(room->def.id);
        room->setRenderVisible(enabled);
        if (enabled)
            m_renderRoomIds.push_back(room->def.id);
    }
    qDebug() << "render rooms for" << currentRoomId << ":" << m_renderRoomIds;
    syncTextureStreaming(true);
}

void RoomManager::tickTextureStreaming()
{
    if (!m_streamClock.isValid() || m_renderRoomIds.isEmpty())
        return;
    const qint64 now = m_streamClock.elapsed();
    if (now - m_lastStreamTickMs < 1000)
        return;
    m_lastStreamTickMs = now;
    syncTextureStreaming(false);
}

void RoomManager::syncTextureStreaming(bool syncCurrentRoom)
{
    if (!m_streamClock.isValid())
        m_streamClock.start();
    const qint64 now = m_streamClock.elapsed();

    static constexpr int kMaxResidentRooms = 8;
    static constexpr qint64 kEvictCooldownMs = 5000;

    // 1. 高优先级：当前可见渲染房间。
    QSet<QString> highRooms;
    for (const QString &id : m_renderRoomIds) {
        highRooms.insert(id);
        m_roomLastVisibleMs.insert(id, now);
    }

    // 2. 预热环：与可见房间直接相邻（1 跳）的房间。
    QSet<QString> prefetchRooms;
    for (const QString &visId : highRooms) {
        Room *vis = room(visId);
        if (vis == nullptr)
            continue;
        for (Room *cand : m_roomOrder) {
            if (cand == nullptr || highRooms.contains(cand->def.id))
                continue;
            if (cand->def.cell[2] == vis->def.cell[2]
                && roomCellsManhattanAdjacent(cand->def, vis->def)) {
                prefetchRooms.insert(cand->def.id);
            }
        }
        for (const VerticalLinkDef &link : m_def.verticalLinks) {
            if (!linkActive(link))
                continue;
            if (link.lower == visId && !highRooms.contains(link.upper))
                prefetchRooms.insert(link.upper);
            else if (link.upper == visId && !highRooms.contains(link.lower))
                prefetchRooms.insert(link.lower);
        }
    }

    // 3. LRU 保留池：高优先级 + 预热 + 仍在 5 秒冷却期内或总房间数未超上限的历史访问房间。
    QSet<QString> keepRooms = highRooms;
    keepRooms.unite(prefetchRooms);

    QList<QPair<qint64, QString>> lruCandidates;
    for (auto it = m_roomLastVisibleMs.constBegin(); it != m_roomLastVisibleMs.constEnd(); ++it) {
        if (keepRooms.contains(it.key()))
            continue;
        lruCandidates.push_back({it.value(), it.key()});
    }
    std::sort(lruCandidates.begin(), lruCandidates.end(),
              [](const auto &a, const auto &b) { return a.first > b.first; });
    for (const auto &entry : lruCandidates) {
        const bool inCooldown = (now - entry.first) < kEvictCooldownMs;
        if (inCooldown || keepRooms.size() < kMaxResidentRooms)
            keepRooms.insert(entry.second);
    }

    QVector<int> highMats;
    QVector<int> prefetchMats;
    QSet<int> keepMats;

    auto collectRoomMats = [&](const QString &roomId, QVector<int> *targetList) {
        Room *r = room(roomId);
        if (r == nullptr)
            return;
        for (int matId : r->streamableMaterialIds) {
            keepMats.insert(matId);
            if (targetList != nullptr)
                targetList->push_back(matId);
        }
    };

    // 当前房间排最前，保证优先解码。
    if (Room *cur = room(m_renderRoomId)) {
        if (syncCurrentRoom && !cur->streamableMaterialIds.isEmpty())
            textureStreamer.ensureLoadedSync(cur->streamableMaterialIds);
        collectRoomMats(m_renderRoomId, &highMats);
    }
    for (const QString &id : highRooms) {
        if (id != m_renderRoomId)
            collectRoomMats(id, &highMats);
    }
    for (const QString &id : prefetchRooms)
        collectRoomMats(id, &prefetchMats);
    for (const QString &id : keepRooms) {
        if (!highRooms.contains(id) && !prefetchRooms.contains(id))
            collectRoomMats(id, nullptr);
    }

    textureStreamer.updateResidentSet(highMats, prefetchMats, keepMats);
}

void RoomManager::rebuildStaticBVH(Room *room)
{
    if (room == nullptr || room->sceneRoot == nullptr)
        return;
    const QList<Mesh> meshes = room->sceneRoot->forEach(
        [](const MeshActor *actor) -> Mesh {
            return actor->isStatic ? actor->mesh : Mesh{};
        });
    room->staticBVH = buildStaticBVHFromMeshes(meshes);
    qDebug() << "room static BVH:" << room->def.id
             << room->staticBVH.size() << "nodes";
}

void RoomManager::buildStaticCollisionBVHs()
{
    for (Room *room : m_roomOrder)
        rebuildStaticBVH(room);
    // 重新建树后强制下一次 updateRoomUi 重新提交 active tree 指针。
    m_collisionRoomId.clear();
}

void RoomManager::updateCollisionRooms(const QString &currentRoomId)
{
    if (m_collisionRoomId == currentRoomId)
        return;
    m_collisionRoomId = currentRoomId;

    Room *current = room(currentRoomId);
    QSet<QString> wanted;
    if (current == nullptr) {
        for (Room *room : m_roomOrder)
            wanted.insert(room->def.id);
    } else {
        wanted.insert(current->def.id);
        const RoomDef &currentDef = current->def;
        for (Room *room : m_roomOrder) {
            if (room == current || room->def.cell[2] != currentDef.cell[2])
                continue;
            if (roomCellsManhattanAdjacent(room->def, currentDef))
                wanted.insert(room->def.id);
        }
        for (const VerticalLinkDef &link : m_def.verticalLinks) {
            if (!linkActive(link))
                continue;
            if (link.lower == current->def.id)
                wanted.insert(link.upper);
            else if (link.upper == current->def.id)
                wanted.insert(link.lower);
        }
        // 翻窗等非 grid 邻接在过渡期间也需要两侧房间的静态几何。
        for (const PortalDef &portal : m_def.portals) {
            if (portal.fromRoom == current->def.id)
                wanted.insert(portal.toRoom);
            else if (portal.toRoom == current->def.id)
                wanted.insert(portal.fromRoom);
        }
    }

    m_collisionRoomIds.clear();
    QList<const BVHTree<Triangle>*> trees;
    for (Room *room : m_roomOrder) {
        if (!wanted.contains(room->def.id))
            continue;
        m_collisionRoomIds.push_back(room->def.id);
        trees.push_back(&room->staticBVH);
    }
    if (m_stage != nullptr)
        m_stage->setActiveStaticCollisionTrees(trees);
    qDebug() << "collision rooms for" << currentRoomId << ":" << m_collisionRoomIds;
}

bool RoomManager::levelRotates(int level) const
{
    return m_floorRoot != nullptr && m_def.floorRotation.floors.contains(level);
}

bool RoomManager::linkActive(const VerticalLinkDef &link) const
{
    return !m_inactiveLinks.contains(linkKey(link));
}

// 垂直连接的开关会改变渲染/碰撞房间集合，清掉缓存后按当前房间重算。
void RoomManager::refreshRoomSets()
{
    const QString renderId = m_renderRoomId;
    const QString collisionId = m_collisionRoomId;
    m_renderRoomId.clear();
    m_collisionRoomId.clear();
    if (!renderId.isEmpty())
        updateRenderRooms(renderId);
    if (!collisionId.isEmpty())
        updateCollisionRooms(collisionId);
}

void RoomManager::bindLinkEvents()
{
    for (const VerticalLinkDef &link : m_def.verticalLinks) {
        if (link.enableEvent.isEmpty() && link.disableEvent.isEmpty())
            continue;
        const QString key = linkKey(link);
        m_inactiveLinks.insert(key);
        if (!link.enableEvent.isEmpty()) {
            m_events.on(link.enableEvent, [this, key] {
                if (m_inactiveLinks.remove(key))
                    refreshRoomSets();
            });
        }
        if (!link.disableEvent.isEmpty()) {
            m_events.on(link.disableEvent, [this, key] {
                if (!m_inactiveLinks.contains(key)) {
                    m_inactiveLinks.insert(key);
                    refreshRoomSets();
                }
            });
        }
    }
}

// connections 表按目标分发：挡板走 setBlockerEnabled，其余交给 DoorSystem。
void RoomManager::bindConnections()
{
    QList<ConnectionDef> doorConnections;
    for (const ConnectionDef &connection : m_def.connections) {
        const bool isBlocker = std::any_of(
            m_blockers.cbegin(), m_blockers.cend(),
            [&connection](const BlockerRuntime &blocker) {
                return blocker.room != nullptr
                    && blocker.room->def.id == connection.room
                    && blocker.marker == connection.marker;
            });
        if (!isBlocker) {
            doorConnections.push_back(connection);
            continue;
        }

        bool enable = false;
        if (connection.action == QLatin1String("enable")) {
            enable = true;
        } else if (connection.action != QLatin1String("disable")) {
            qWarning() << "blocker connection: bad action:" << connection.event
                       << connection.room << connection.marker
                       << connection.action;
            continue;
        }
        const QString room = connection.room;
        const QString marker = connection.marker;
        m_events.on(connection.event, [this, room, marker, enable] {
            setBlockerEnabled(room, marker, enable);
        });
    }
    m_doorSystem.bindConnections(doorConnections, m_events);
}

// 旋转楼层挂在 m_floorRoot 下；节点本身是恒等变换，所以挂过去不会改变任何
// 世界坐标。之后只需要改这个节点的 transform 就是整层旋转。
void RoomManager::setupFloorRotation(const Vec3 &cellSize, const int *anchorCell,
                                     const Vec3 &anchorMin)
{
    if (!m_def.floorRotation.isValid())
        return;

    m_floorRoot = new GameObject(m_buildingRoot);
    int col0 = 1 << 30, col1 = -(1 << 30), row0 = 1 << 30, row1 = -(1 << 30);
    for (Room *room : m_roomOrder) {
        if (room == nullptr || !levelRotates(room->def.cell[2]))
            continue;
        room->setParent(m_floorRoot);
        int c0 = 0, c1 = 0, r0 = 0, r1 = 0;
        roomCellRange(room->def, c0, c1, r0, r1);
        col0 = std::min(col0, c0);
        col1 = std::max(col1, c1);
        row0 = std::min(row0, r0);
        row1 = std::max(row1, r1);
    }
    if (col0 > col1 || row0 > row1) {
        qWarning() << "floor rotation: no room matches"
                   << m_def.floorRotation.floors;
        return;
    }

    // 旋转中心取旋转楼层 cell 块的中心（3×3 的九宫格就是动力室那一格）。
    // 房间按 AABB min 对齐到 cell 的 min 角，anchor 房间保持原位，所以 cell
    // 的世界原点是 (cellDiff * cellSize + anchorMin) * scale。
    const Vec3 center = {
        (((col0 + col1) * 0.5f - anchorCell[0]) * cellSize.x + anchorMin.x)
            * m_def.scale,
        0.0f,
        (((row0 + row1) * 0.5f - anchorCell[1]) * cellSize.z + anchorMin.z)
            * m_def.scale,
    };
    m_floorRotation = Transform::rotateAroundPoint(center, {0, 1, 0}, 3.1415926f);
    const Transform rootGlobal = m_buildingRoot->getGlobalTransform();
    m_floorWorldDelta = rootGlobal.inverseTransform() * m_floorRotation * rootGlobal;

    m_events.on(m_def.floorRotation.turnEvent, [this] { setFloorsRotated(true); });
    m_events.on(m_def.floorRotation.resetEvent, [this] { setFloorsRotated(false); });
    qDebug() << "floor rotation: floors" << m_def.floorRotation.floors
             << "center" << center.to_string().c_str();
}

void RoomManager::setFloorsRotated(bool rotated)
{
    if (m_floorRoot == nullptr || m_floorsRotated == rotated)
        return;
    m_floorsRotated = rotated;
    m_floorRoot->setTransform(rotated ? m_floorRotation : Transform());
    // 静态 BVH 和碰撞体都是世界空间的：先把顶点重新烘焙，再全部重建。
    if (m_stage != nullptr)
        m_stage->advanceSceneAnimations(0.0f);

    const QString current = m_collisionRoomId;
    for (Room *room : m_roomOrder) {
        if (room != nullptr && levelRotates(room->def.cell[2]))
            rebuildStaticBVH(room);
    }
    m_collisionRoomId.clear();
    if (!current.isEmpty())
        updateCollisionRooms(current);

    for (Door *door : m_doorSystem.doors()) {
        if (door == nullptr)
            continue;
        Room *room = this->room(door->roomId());
        if (room == nullptr || !levelRotates(room->def.cell[2]))
            continue;
        door->updateColliderWorld(room->getGlobalTransform());
        m_doorSystem.rebindCollider(door);
    }

    if (m_stage != nullptr) {
        for (BlockerRuntime &blocker : m_blockers) {
            if (blocker.room == nullptr || blocker.colliderId < 0
                || blocker.root == nullptr
                || !levelRotates(blocker.room->def.cell[2])) {
                continue;
            }
            m_stage->removeDynamicCollider(blocker.colliderId);
            blocker.colliderId = m_stage->addDynamicCollider(
                blocker.root->getGlobalTransform(), blocker.halfSize,
                blocker.enabled);
        }
    }

    m_events.publish(QStringLiteral("floors.rotated"));
    qDebug() << "floors rotated:" << rotated;
}

Room *RoomManager::loadRoomScene(const RoomDef &def)
{
    const QString scenePath = QDir(m_dir).absoluteFilePath(def.scene);
    GameObject *scene = m_stage->loadObj(scenePath, true);
    if (scene == nullptr) {
        qWarning() << "room load failed:" << scenePath;
        return nullptr;
    }

    Room *room = new Room(def, m_buildingRoot);
    scene->setParent(room);
    room->sceneRoot = scene;

    const float scale = m_def.scale;
    {
        const auto &materials = assetManager.getMaterials();
        scene->forEach([scale, room, &materials](MeshActor *actor) {
            actor->setScale(scale);
            actor->shaderConfigOverride = ShaderConfig::DisableLightModel;
            const int matId = int(actor->mesh.materialID);
            if (matId >= 0 && matId < int(materials.size()) && materials[matId].streamable)
                room->streamableMaterialIds.insert(matId);
        });
    }

    // 双套烘焙：材质贴图旁边有 <同名>_lit.<后缀> 时，登记一组闪烁用的
    // normal/lit 材质对。lit 材质只登记不立即解码，跟随房间一起流式加载。
    struct PendingLightPair
    {
        MeshActor *actor = nullptr;
        int normalMaterial = -1;
        QString litPath;
    };
    QList<PendingLightPair> pendingLightPairs;
    {
        const auto &materials = assetManager.getMaterials();
        scene->forEach([&](MeshActor *actor) {
            const int matId = int(actor->mesh.materialID);
            if (matId < 0 || matId >= int(materials.size()))
                return;
            const QString &source = materials[matId].sourcePath;
            if (source.isEmpty())
                return;
            const QFileInfo fi(source);
            const QString litPath = fi.absolutePath() + QLatin1Char('/')
                + fi.completeBaseName() + QStringLiteral("_lit.") + fi.suffix();
            if (QFileInfo::exists(litPath))
                pendingLightPairs.push_back({actor, matId, litPath});
        });
    }
    QHash<int, int> litMaterialFor;
    for (const PendingLightPair &pending : pendingLightPairs) {
        int litId = litMaterialFor.value(pending.normalMaterial, -1);
        if (litId < 0) {
            const bool keepAlpha = assetManager.getMaterials()[pending.normalMaterial].keepAlpha;
            litId = assetManager.addStreamableMaterial(pending.litPath, keepAlpha);
            if (litId < 0) {
                qWarning() << "lit texture rejected:" << pending.litPath;
                continue;
            }
            litMaterialFor.insert(pending.normalMaterial, litId);
            room->streamableMaterialIds.insert(litId);
        }
        room->lightPairs.push_back({pending.actor, pending.normalMaterial, litId});
    }
    if (!room->lightPairs.isEmpty())
        qInfo() << "room lighting pairs:" << def.id << room->lightPairs.size();

    if (!computeBounds(room)) {
        qWarning() << "room has no mesh bounds:" << def.id;
    }

    // INTERACT_<id>：房间 OBJ 里的真实几何，既参与渲染，也作为可交互目标。
    // 同一 id 的多个材质 submesh 会合并进同一个 target，瞄准时一起高亮。
    const QString interactPrefix = QStringLiteral("INTERACT_");
    scene->forEach([&](MeshActor *actor) {
        const QString name = actor->objectName();
        if (!name.startsWith(interactPrefix, Qt::CaseInsensitive))
            return;
        const QString id = name.mid(interactPrefix.size());
        if (id.isEmpty())
            return;
        ensureInteractTarget(room, id).interactMeshes.push_back(actor);
        qDebug() << "interact object:" << def.id << id
                 << "mesh" << actor->meshID;
    });
    return room;
}

bool RoomManager::computeBounds(Room *room)
{
    if (room == nullptr || room->sceneRoot == nullptr) return false;
    const bool ok = objectLocalBounds(room->sceneRoot, room->localMin, room->localMax);
    if (ok) room->localCenter = (room->localMin + room->localMax) * 0.5f;
    return ok;
}

InteractTarget *RoomManager::findInteractableById(const QString &id)
{
    for (InteractTarget &target : m_interactables) {
        if (target.id == id)
            return &target;
    }
    return nullptr;
}

InteractTarget &RoomManager::ensureInteractTarget(Room *room, const QString &id)
{
    for (InteractTarget &target : m_interactables) {
        if (target.room == room && target.id == id)
            return target;
    }
    m_interactables.push_back(InteractTarget{});
    InteractTarget &target = m_interactables.last();
    target.room = room;
    target.id = id;
    return target;
}

static QImage woodBlockerTexture(const QColor &base)
{
    const QColor wood = base.isValid() ? base : QColor(0x8a, 0x5a, 0x32);
    QImage img(128, 128, QImage::Format_ARGB32_Premultiplied);
    img.fill(wood);

    QPainter painter(&img);
    QLinearGradient grain(0, 0, 128, 0);
    grain.setColorAt(0.0, wood.lighter(112));
    grain.setColorAt(0.45, wood);
    grain.setColorAt(1.0, wood.darker(118));
    painter.fillRect(img.rect(), grain);

    // 固定的木纹线，避免每次启动纹理不同。
    for (int i = 0; i < 17; ++i) {
        const int y = 5 + i * 7;
        painter.setPen(QPen(i % 3 == 0 ? wood.darker(165)
                                       : wood.darker(135),
                            i % 3 == 0 ? 2.0 : 1.0));
        painter.drawLine(0, y, 128, y + (i % 2 ? 2 : -2));
    }
    for (int i = 0; i < 3; ++i) {
        painter.setPen(QPen(wood.darker(180), 2.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(22 + i * 41, 24 + i * 31), 5, 9);
    }
    return img;
}

static Mesh blockerBoxMesh(float width, float height, float depth,
                           ushort materialID)
{
    Mesh mesh;
    mesh.materialID = materialID;

    const float x = width * 0.5f;
    const float y = height * 0.5f;
    const float z = depth * 0.5f;
    const Vec3 corners[6][4] = {
        {{-x, -y,  z}, { x, -y,  z}, { x,  y,  z}, {-x,  y,  z}}, // front
        {{-x, -y, -z}, { x, -y, -z}, { x,  y, -z}, {-x,  y, -z}}, // back
        {{-x, -y, -z}, {-x, -y,  z}, {-x,  y,  z}, {-x,  y, -z}}, // left
        {{ x, -y, -z}, { x, -y,  z}, { x,  y,  z}, { x,  y, -z}}, // right
        {{-x, -y, -z}, { x, -y, -z}, { x, -y,  z}, {-x, -y,  z}}, // top
        {{-x,  y, -z}, { x,  y, -z}, { x,  y,  z}, {-x,  y,  z}}, // bottom
    };
    const Vec3 uvs[4] = {
        {0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
    };

    for (const auto &face : corners) {
        const uint base = uint(mesh.vertices.size());
        for (int i = 0; i < 4; ++i)
            mesh.vertices.push_back({face[i], uvs[i]});

        Triangle a;
        a.vid[0] = base;
        a.vid[1] = base + 1;
        a.vid[2] = base + 2;
        a.materialID = materialID;
        Triangle b;
        b.vid[0] = base;
        b.vid[1] = base + 2;
        b.vid[2] = base + 3;
        b.materialID = materialID;
        mesh.triangles.push_back(a);
        mesh.triangles.push_back(b);
    }
    return mesh;
}

void RoomManager::createBlocker(Room *room, const RoomMarker &marker,
                                const BlockerDef &def)
{
    if (room == nullptr || m_stage == nullptr)
        return;

    const float width = std::max(marker.width, 0.1f);
    const float height = std::max(marker.height, 0.1f);
    const float depth = def.depth > 0.0f
        ? def.depth : std::max(marker.thickness, 0.2f);
    const int materialID = assetManager.addMaterial(woodBlockerTexture(def.color));
    if (materialID < 0)
        return;

    const int meshID = m_stage->addRuntimeMesh(
        blockerBoxMesh(width, height, depth, ushort(materialID)));

    auto *root = new GameObject(room);
    Transform local;
    local.translation = marker.position * m_def.scale;
    local.rotation = Mat3(marker.basisX, marker.basisY, marker.basisZ);
    root->setTransform(local);

    auto *actor = new MeshActor(meshID, false, root);
    actor->setScale(m_def.scale);
    actor->shaderConfigOverride = ShaderConfig::DisableLightModel
                                | ShaderConfig::DisableBackCulling;

    const Transform roomWorld = room->getGlobalTransform();
    const Vec3 halfSize = {0.5f * width * m_def.scale,
                           0.5f * height * m_def.scale,
                           0.5f * depth * m_def.scale};
    const int colliderID = m_stage->addDynamicCollider(
        local * roomWorld, halfSize, true);

    m_blockers.push_back({room, marker.id, root, actor, colliderID, halfSize, true});
    qDebug() << "blocker:" << room->def.id << marker.id
             << "size" << width << height << depth
             << "collider" << colliderID;
}

bool RoomManager::setBlockerEnabled(const QString &roomId,
                                    const QString &marker, bool enabled)
{
    for (BlockerRuntime &blocker : m_blockers) {
        if (blocker.room == nullptr || blocker.room->def.id != roomId
            || blocker.marker != marker) {
            continue;
        }
        if (blocker.root != nullptr)
            blocker.root->setRenderVisible(enabled);
        if (m_stage != nullptr && blocker.colliderId >= 0)
            m_stage->setDynamicColliderEnabled(blocker.colliderId, enabled);
        blocker.enabled = enabled;
        qDebug() << "blocker" << (enabled ? "enabled" : "disabled")
                 << roomId << marker;
        return true;
    }
    return false;
}

QList<RoomManager::BlockerState> RoomManager::blockerStates() const
{
    QList<BlockerState> states;
    for (const BlockerRuntime &blocker : m_blockers) {
        if (blocker.room == nullptr)
            continue;
        states.push_back({blocker.room->def.id, blocker.marker,
                          blocker.enabled});
    }
    return states;
}

void RoomManager::applyInteractionFacts(const WorldState &world)
{
    for (InteractTarget &target : m_interactables) {
        if (target.room == nullptr)
            continue;
        const QString base = target.room->def.id
                           + QLatin1Char('.') + target.id;
        if (!target.pickupItem.isEmpty()) {
            const bool taken = world.hasFact(QStringLiteral("taken.") + base);
            target.collected = taken;
            if (target.sprite != nullptr)
                target.sprite->setRenderVisible(!taken);
        }
        if (!target.story.isEmpty())
            target.storyPlayed = world.hasFact(QStringLiteral("flag.story.") + base);
    }
    setRoomPowered(QStringLiteral("room_locker"),
                   !world.hasFact(QStringLiteral("event.puzzle_electro.solved")));
}

bool RoomManager::setRoomPowered(const QString &roomId, bool powered)
{
    RoomLighting *lighting = m_roomLighting.value(roomId, nullptr);
    if (lighting == nullptr)
        return false;
    lighting->setPowered(powered);
    return true;
}

bool RoomManager::roomPowered(const QString &roomId) const
{
    const RoomLighting *lighting = m_roomLighting.value(roomId, nullptr);
    return lighting != nullptr && lighting->powered();
}

void RoomManager::createRoomObjects(Room *room)
{
    if (room == nullptr) return;
    const QString roomDir = QFileInfo(QDir(m_dir).absoluteFilePath(room->def.scene)).absolutePath();
    const QString manifestPath = room->def.markers.isEmpty()
        ? QString()
        : QDir(m_dir).absoluteFilePath(room->def.markers);
    const QList<RoomMarker> markers = RoomManifest::load(manifestPath);
    const float scale = m_def.scale;
    const Vec3 roomCenter = room->localCenter;

    auto addHotspot = [&](const RoomMarker &m) {
        Hotspot *h = new Hotspot(room);
        h->id = m.id;
        h->center = m.position * scale;
        Vec3 half = m.halfSize;
        if (half.len() < 1e-5f)
            half = {0.5f * m.width, 0.5f * m.height, 0.5f * std::max(m.thickness, 0.2f)};
        h->halfSize = half * scale;
        h->setObjectName(m.name);
        Transform t;
        t.translation = h->center;
        t.rotation = Mat3(m.basisX, m.basisY, m.basisZ);
        h->setTransform(t);
        return h;
    };

    for (const RoomMarker &m : markers) {
        // 名字虽然来自 PH_DOOR，但 blocker 不走门状态/动画；直接生成木色方块。
        if (const BlockerDef *blocker =
                findBlocker(m_def, room->def.id, m.id)) {
            createBlocker(room, m, *blocker);
            continue;
        }

        if (m.type == "SPR") {
            MeshActor *sprite = createSpriteActor(room, m, roomDir, scale, m_stage,
                                                  roomCenter, m_def, m_itemDb);
            // 缺贴图的 SPR 按约定隐藏：createSpriteActor 返回 nullptr，
            // 这里不建 InteractTarget，玩家不会瞄到隐形交互物。
            if (sprite != nullptr) {
                const TextSpriteDef *textSprite = findTextSprite(m_def, room->def.id, m.id);
                // 纯文字提示默认只显示，不创建交互目标；需要交互时在
                // textSprites 里显式写 interactive: true。
                if (textSprite == nullptr || textSprite->interactive) {
                    InteractTarget &target = ensureInteractTarget(room, m.id);
                    target.sprite = sprite;
                    if (const ClockDef *clock = findClock(m_def, room->def.id, m.id)) {
                        int displayHour = clock->hour % 12;
                        if (displayHour <= 0)
                            displayHour += 12;
                        const int displayMinute = ((clock->minute % 60) + 60) % 60;
                        target.prompt = clock->prompt.isEmpty()
                            ? QStringLiteral("查看 时钟") : clock->prompt;
                        target.notice = clock->notice.isEmpty()
                            ? QStringLiteral("时钟显示 %1:%2。")
                                  .arg(displayHour)
                                  .arg(displayMinute, 2, 10, QLatin1Char('0'))
                            : clock->notice;
                        qDebug() << "clock:" << m.id
                                 << "source" << m.position.to_string().c_str()
                                 << "world" << roomSourceToWorld(room, m.position).to_string().c_str()
                                 << "time" << clock->hour << clock->minute;
                    } else if (textSprite != nullptr) {
                        target.prompt = textSprite->prompt.isEmpty()
                            ? QStringLiteral("查看 提示") : textSprite->prompt;
                        target.notice = textSprite->notice.isEmpty()
                            ? textSprite->text : textSprite->notice;
                    }
                }
            }
        } else if (m.type == "HOT" || m.type == "TRIG") {
            Hotspot *hotspot = addHotspot(m);
            ensureInteractTarget(room, m.id).hotspot = hotspot;
        } else if (m.type == "DOOR" || m.type == "WIN") {
            const bool elevatorDoor = m.type == "DOOR"
                && (m.id.contains(QStringLiteral("elevator"), Qt::CaseInsensitive)
                    || m.name.contains(QStringLiteral("elevator"), Qt::CaseInsensitive));
            Door *door = elevatorDoor
                ? createSlidingDoorFromMarker(room, m, scale, m_stage)
                : createDoorFromMarker(room, m, roomDir, scale, m_stage, roomCenter);
            if (door != nullptr) {
                m_doorSystem.addDoor(door);
                // 电梯门完全由召梯键/面板控制，不提供玩家直接开关的 F 交互。
                if (!elevatorDoor) {
                    InteractTarget &target = ensureInteractTarget(room, m.id);
                    target.door = door;
                    // 门板打开后会移开，门口的固定 hotspot 继续负责关窗/翻窗。
                    target.hotspot = addHotspot(m);
                }
            } else if (!elevatorDoor) {
                qWarning() << "door marker degraded to hotspot:" << m.name;
                Hotspot *hotspot = addHotspot(m);
                ensureInteractTarget(room, m.id).hotspot = hotspot;
            }
        } else {
            qWarning() << "unknown marker type:" << m.type << m.name;
        }
    }
}

bool RoomManager::loadBuilding(const QString &path)
{
    m_def = BuildingManifest::load(path);
    m_dir = QFileInfo(path).absolutePath();
    if (m_def.rooms.isEmpty()) {
        qWarning() << "building has no rooms:" << path;
        return false;
    }

    m_buildingRoot = new GameObject(m_stage->root);
    Transform buildingT;
    if (m_def.flipX)
        buildingT = Transform::rotateAroundAxis({1, 0, 0}, 3.1415926f);
    buildingT = buildingT * Transform::translate({0.0f, m_def.floorOffsetY, 0.0f});
    m_buildingRoot->setTransform(buildingT);

    for (const RoomDef &def : m_def.rooms) {
        Room *room = loadRoomScene(def);
        if (room == nullptr) continue;
        m_rooms.insert(def.id, room);
        m_roomOrder.push_back(room);
    }
    if (m_roomOrder.isEmpty()) return false;

    // grid cell 尺寸取普通 1×1×1 房间非 PH AABB 的各轴最大值。
    // 泳池这类 1×2×1.5 的异形房间不参与，避免把自己的大 AABB 算成
    // 整栋楼的基础格尺寸、把所有楼层顶高。
    Vec3 cellSize;
    bool hasRegularRoom = false;
    for (Room *room : m_roomOrder) {
        if (!roomIsRegularCell(room->def))
            continue;
        const Vec3 size = room->localMax - room->localMin;
        cellSize.x = std::max(cellSize.x, size.x);
        cellSize.y = std::max(cellSize.y, size.y);
        cellSize.z = std::max(cellSize.z, size.z);
        hasRegularRoom = true;
    }
    if (!hasRegularRoom) {
        for (Room *room : m_roomOrder) {
            const Vec3 size = room->localMax - room->localMin;
            cellSize.x = std::max(cellSize.x, size.x);
            cellSize.y = std::max(cellSize.y, size.y);
            cellSize.z = std::max(cellSize.z, size.z);
        }
    }

    Room *anchor = room(m_def.anchorRoom);
    if (anchor == nullptr) anchor = m_roomOrder.first();
    const Vec3 anchorMin = anchor->localMin;
    const int *anchorCell = anchor->def.cell;

    // 房间本地 AABB min 对齐到 cell 的 min 角；anchor 房间保持原来的世界位置。
    for (Room *room : m_roomOrder) {
        const RoomDef &def = room->def;
        const Vec3 cellOrigin = {
            (def.cell[0] - anchorCell[0]) * cellSize.x,
            (def.cell[2] - anchorCell[2]) * cellSize.y,
            (def.cell[1] - anchorCell[1]) * cellSize.z,
        };
        const Vec3 localDelta = room->localMin - anchorMin;
        const Vec3 placement = (cellOrigin - localDelta) * m_def.scale;
        const float yaw = def.yaw * 3.1415926f / 180.0f;
        room->setTransform(Transform::rotateAroundAxis({0, 1, 0}, yaw)
                         * Transform::translate(placement));
    }

    setupFloorRotation(cellSize, anchorCell, anchorMin);

    for (Room *room : m_roomOrder) {
        const Vec3 wmin = roomSourceToWorld(room, room->localMin);
        const Vec3 wmax = roomSourceToWorld(room, room->localMax);
        qDebug() << "room world bounds:" << room->def.id
                 << wmin.to_string().c_str() << wmax.to_string().c_str();
    }

    for (Room *room : m_roomOrder)
        createRoomObjects(room);

    // 只有登记了 *_lit 材质对的房间才需要电光控制器。
    for (Room *room : m_roomOrder) {
        if (room->lightPairs.isEmpty())
            continue;
        m_roomLighting.insert(room->def.id, new RoomLighting(room));
    }

    // 通用 3D 交互物：把配置里的提示/文本挂到已有的 HOT/TRIG/SPR target。
    for (const InteractionDef &def : m_def.interactions) {
        Room *interactionRoom = room(def.room);
        InteractTarget *target = nullptr;
        if (interactionRoom != nullptr) {
            for (InteractTarget &candidate : m_interactables) {
                if (candidate.room == interactionRoom && candidate.id == def.marker) {
                    target = &candidate;
                    break;
                }
            }
        }
        if (target == nullptr) {
            qWarning() << "interaction target not found:" << def.room << def.marker;
            continue;
        }
        target->prompt = def.prompt;
        target->notice = def.notice;
        target->story = def.story;
        qDebug() << "interaction:" << def.room << def.marker
                 << "prompt" << def.prompt
                 << "notice" << def.notice
                 << "story" << def.story;
    }

    // 通用拾取配置：把 marker 绑定到 inventory item。
    for (const PickupDef &def : m_def.pickups) {
        Room *pickupRoom = room(def.room);
        InteractTarget *target = nullptr;
        if (pickupRoom != nullptr) {
            for (InteractTarget &candidate : m_interactables) {
                if (candidate.room == pickupRoom && candidate.id == def.marker) {
                    target = &candidate;
                    break;
                }
            }
        }
        if (target == nullptr) {
            qWarning() << "pickup target not found:" << def.room << def.marker;
            continue;
        }
        target->pickupItem = def.item;
        qDebug() << "pickup:" << def.room << def.marker << "->" << def.item;
    }

    createPuzzles(true);

    // portal 挂到门/窗实体上，交互时由 DoorSystem 决定是否翻窗/进入。
    for (const PortalDef &portal : m_def.portals) {
        Door *door = m_doorSystem.findDoor(portal.fromRoom, portal.marker);
        if (door == nullptr) {
            qWarning() << "portal marker not found:" << portal.fromRoom << portal.marker;
            continue;
        }
        door->setPortalId(portal.id);
    }

    for (const LockDef &lock : m_def.locks)
        m_doorSystem.applyLock(lock);
    m_doorSystem.bindStates(m_def.doorStates);
    bindConnections();
    bindLinkEvents();

    // 电流机关（405 面板）解开后给更衣室断电；只做这一次，直接按房间 id 挂。
    m_events.on(QStringLiteral("puzzle_electro.solved"), [this] {
        setRoomPowered(QStringLiteral("room_locker"), false);
    });
    const bool electroSolved = m_worldState != nullptr
        && m_worldState->hasFact(QStringLiteral("event.puzzle_electro.solved"));
    setRoomPowered(QStringLiteral("room_locker"), !electroSolved);

    qDebug() << "room grid cell size:" << cellSize.x << cellSize.y << cellSize.z
             << "rooms:" << m_roomOrder.size();
    return true;
}

void RoomManager::resetPuzzles()
{
    for (InteractTarget &target : m_interactables)
        target.puzzle = nullptr;
    qDeleteAll(m_puzzles);
    m_puzzles.clear();
    createPuzzles(false);
}

void RoomManager::createPuzzles(bool adjustSprites)
{
    m_dynamicCodes.clear();

    // Puzzle 只是给现有 SPR target 附加配置和状态，不额外生成场景对象。
    for (const PuzzleDef &def : m_def.puzzles) {
        Room *puzzleRoom = room(def.room);
        InteractTarget *target = nullptr;
        if (puzzleRoom != nullptr) {
            for (InteractTarget &candidate : m_interactables) {
                if (candidate.room == puzzleRoom && candidate.id == def.marker) {
                    target = &candidate;
                    break;
                }
            }
        }
        if (target == nullptr) {
            qWarning() << "puzzle target not found:" << def.room << def.marker;
            continue;
        }

        Puzzle *puzzle = createPuzzle(def, target->sprite);
        if (puzzle == nullptr)
            continue;
        puzzle->setWorldState(m_worldState);

        // marker 只是占位；需要时按配置把世界 sprite 对到实际模型尺寸/表面。
        if (adjustSprites && target->sprite != nullptr) {
            if (def.spriteSize[0] > 0.0f || def.spriteSize[1] > 0.0f)
                resizeSpriteQuad(m_stage, target->sprite, def.spriteSize[0],
                                 def.spriteSize[1]);
            if (def.spriteOffset[0] != 0.0f || def.spriteOffset[1] != 0.0f
                || def.spriteOffset[2] != 0.0f)
                offsetSpriteQuad(target->sprite, def.spriteOffset, m_def.scale);
        }

        // 具体 puzzle 自己决定 3D 世界里长什么样。
        puzzle->applyWorldAppearance(target->sprite);

        target->puzzle = puzzle;
        m_puzzles.push_back(puzzle);
        const QString codeId = puzzle->codeId();
        if (!codeId.isEmpty()) {
            const QString generated = puzzle->generateRandomPassword();
            if (!generated.isEmpty())
                m_dynamicCodes.setCode(codeId, generated);
            auto sync = [this, puzzle, codeId] {
                const QString value = m_dynamicCodes.code(codeId);
                if (!value.isEmpty())
                    puzzle->applyDynamicPassword(value);
            };
            sync();
            QObject::connect(&m_dynamicCodes, &DynamicCodeRegistry::codesChanged,
                             puzzle, sync);
        }
        puzzle->bindDynamicCodes(&m_dynamicCodes);
        qDebug() << "puzzle:" << def.room << def.marker << "kind" << def.kind;
    }
}
