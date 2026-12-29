#include "roommanager.h"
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
#include <QJsonArray>
#include <QLinearGradient>
#include <QPainter>
#include <QTransform>
#include <algorithm>
#include <atomic>
#include <thread>
#include <cmath>
#include <memory>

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
float RoomManager::castRoomRay(const Room *room, const Vec3 &origin, const Vec3 &dir,
                               float maxDist, Vec3 *hitNormal)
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
            if (t > 1e-4f && t < nearest) {
                nearest = t;
                if (hitNormal)
                    *hitNormal = (det > 0 ? e1.cross(e2) : e2.cross(e1)).normalized();
            }
        }
    });
    return nearest;
}

static MeshActor *spriteQuad(GameObject *parent, Stage3D *stage, float scale,
                             float w, float h, int materialID)
{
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
    auto *actor = new MeshActor(meshID, false, parent);
    actor->setScale(scale);
    actor->shaderConfigOverride = ShaderConfig::UseAlphaBitmap;
    return actor;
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
    const PickupDef *pickup = findPickup(building, room->def.id, m.id);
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
        if (pickup) {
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

    Vec3 basisX = m.basisX;
    Vec3 basisY = m.basisY;
    Vec3 basisZ = m.basisZ;
    // 朝向必须朝开阔的一侧。marker 贴墙时，沿 ±basisZ 各打一条短射线：
    // 近的一侧是墙，远的一侧才是房间。
    constexpr float probeDist = 2.5f;
    const PuzzleDef *puzzle = findPuzzle(building, room->def.id, m.id);
    const bool align = (puzzle && puzzle->config.value("alignToSurface").toBool())
        || (pickup && pickup->alignToSurface);
    Vec3 plusNormal, minusNormal;
    const float openPlus = RoomManager::castRoomRay(room, m.position, basisZ, probeDist,
                                                    align ? &plusNormal : nullptr);
    const float openMinus = RoomManager::castRoomRay(room, m.position, -basisZ, probeDist,
                                                     align ? &minusNormal : nullptr);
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

    // 机关面板和装饰贴花贴合最近的表面。上面的探测结果仍对应翻转前的法线。
    const float surfaceDist = flip ? openPlus : openMinus;
    const bool snapToSurface = surfaceDist < probeDist - 1e-3f
        && (m.type == "DECAL" || puzzle || align);

    const int materialID = textureStreamer.addSprite(img);
    if (materialID < 0) return nullptr;
    room->streamableMaterialIds.insert(materialID);
    MeshActor *actor = spriteQuad(room, stage, scale, w, h, materialID);
    Transform t;
    if (snapToSurface) {
        const Vec3 hit = m.position - basisZ * surfaceDist;
        // 倾斜的 PH（如四北地面）只提供贴花的朝向，平面由命中的三角面决定。
        if (align) {
            const Vec3 normal = flip ? plusNormal : minusNormal;
            if (normal.dot(basisZ) > 0.9f) {
                basisZ = normal;
                basisY = basisZ.cross(basisX).normalized();
                basisX = basisY.cross(basisZ);
            }
        }
        // 0.05 个模型源单位 ≈ scale=28 时的 1.4 世界单位，足够脱离墙面
        // 的深度精度，又不会在视觉上离开墙面。
        constexpr float surfaceOffset = 0.05f;
        t.translation = (hit + basisZ * surfaceOffset) * scale;
    } else {
        // Box marker 的 position 在体积中心；道具卡要贴在朝向房间的那一面，
        // 否则会有一半埋在墙/洗手台里，被深度测试切掉。
        const float surfaceOffset = 0.5f * std::max(m.thickness, 0.0f) * scale;
        t.translation = m.position * scale + basisZ * surfaceOffset;
    }
    t.rotation = Mat3(basisX, basisY, basisZ);
    actor->setTransform(t);
    actor->shaderConfigOverride |= ShaderConfig::DisableBackCulling;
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
    Vec3 lo, hi;
    bool inferredRight = false;
};
static QHash<QString, DoorAssetCacheEntry> g_doorAssetCache;

static DoorAssetCacheEntry doorAsset(const QString &path, const RoomMarker &m, Stage3D *stage)
{
    QString key = QFileInfo(path).canonicalFilePath();
    if (key.isEmpty()) key = QFileInfo(path).absoluteFilePath();
    // 同款门有不同宽度的门洞。按尺寸缓存网格，贴图仍按文件共享。
    const bool fit = m.type == "DOOR" && m.width > 0 && m.height > 0;
    if (fit)
        key += QStringLiteral(":%1x%2").arg(m.width, 0, 'f', 3).arg(m.height, 0, 'f', 3);
    auto it = g_doorAssetCache.constFind(key);
    if (it != g_doorAssetCache.constEnd()) return it.value();

    std::unique_ptr<GameObject> tmpl(stage->loadObj(path, false));
    DoorAssetCacheEntry entry;
    if (!tmpl || !objectLocalBounds(tmpl.get(), entry.lo, entry.hi))
        return {};

    const Vec3 size = entry.hi - entry.lo;
    const Vec3 center = (entry.lo + entry.hi) * 0.5f;
    if (size.x < 1e-5f || size.y < 1e-5f)
        return {};
    double bias = 0;
    tmpl->forEach([&](const MeshActor *actor) {
        entry.meshIDs.append(actor->meshID);
        Mesh mesh = actor->mesh;
        for (Vertex &v : mesh.vertices) {
            bias += v.pos.x - center.x;
            if (fit) {
                // 仅适配宽高，保留门板厚度、把手深度和烘焙 UV。
                v.pos.x = (v.pos.x - center.x) * m.width / size.x;
                v.pos.y = (v.pos.y - entry.lo.y) * m.height / size.y;
                v.pos.z -= center.z;
            }
        }
        if (fit) {
            for (Triangle &tri : mesh.triangles) {
                const Vec3 a = mesh.vertices[tri.vid[0]].pos;
                tri.hardNormal = (mesh.vertices[tri.vid[1]].pos - a)
                                     .cross(mesh.vertices[tri.vid[2]].pos - a).normalized();
            }
            stage->updateRuntimeMesh(actor->meshID, mesh);
        }
    });
    if (fit) {
        entry.lo = {-0.5f * m.width, 0, -0.5f * size.z};
        entry.hi = { 0.5f * m.width, m.height, 0.5f * size.z};
    }
    entry.inferredRight = bias < 0;
    g_doorAssetCache.insert(key, entry);
    return entry;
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

    Door *door = new Door(room->boundaryRoot);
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
    const auto asset = doorAsset(assetPath, m, stage);
    if (asset.meshIDs.isEmpty()) {
        qWarning() << "door load failed:" << assetPath;
        return nullptr;
    }

    GameObject *doorMesh = new GameObject();
    for (uint meshID : asset.meshIDs)
        new MeshActor(meshID, false, doorMesh);

    // 非对称装饰会让顶点均值偏离把手，优先采用门型或 PH 指定的轴侧。
    const bool rightHinge = m.side == "R" || (m.side != "L" && asset.inferredRight);
    const Vec3 assetHinge = {rightHinge ? asset.hi.x : asset.lo.x,
                             asset.lo.y, 0.5f * (asset.lo.z + asset.hi.z)};
    const float leafWidth = m.width > 1e-5f ? m.width : asset.hi.x - asset.lo.x;
    const float leafHeight = m.height > 1e-5f ? m.height : asset.hi.y - asset.lo.y;
    const Vec3 markerHinge = m.position
                           + m.basisX * ((rightHinge ? 0.5f : -0.5f) * leafWidth)
                           + m.basisY * (-0.5f * leafHeight);

    const Vec3 inward = roomCenter - markerHinge;
    const Vec3 leafArm = m.position - markerHinge;
    const float openSign = rotateY(leafArm, 0.2f).dot(inward) >=
                           rotateY(leafArm, -0.2f).dot(inward) ? 1.0f : -1.0f;
    const float openAngle = std::max(std::abs(m.openAngle), 0.2f) * openSign;

    Door *door = new Door(room->boundaryRoot);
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

// 线程只接触暂存的数值数据。主线程在任务结束后接管结果，不跨线程创建 Actor。
struct RoomManager::BuildingLoad {
    enum Phase { Parsing, Attaching, Objects, Puzzles, Collision } phase = Parsing;
    AssetManager assets;
    QList<QList<ObjPart>> scenes;
    std::vector<BVHTree<Triangle>> trees;
    int next = 0;
    bool async = true;
    std::thread worker;
    std::atomic_bool cancelled{false};
    std::atomic_bool done{false};
    std::atomic_int percent{0};

    ~BuildingLoad()
    {
        cancelled = true;
        if (worker.joinable()) worker.join();
    }

    template<class Work>
    void run(Work work)
    {
        done = false;
        auto task = [this, work = std::move(work)]() mutable {
            work();
            done = true;
        };
        // 跳过标题的开发入口仍可同步执行，沿用同一套步骤。
        if (async) worker = std::thread(std::move(task));
        else task();
    }

    void parse(const QStringList &paths)
    {
        QList<qint64> weights;
        qint64 total = 0;
        for (const auto &path : paths) {
            weights.append(std::max<qint64>(1, QFileInfo(path).size()));
            total += weights.last();
        }
        qint64 completed = 0;
        for (int i = 0; i < paths.size() && !cancelled; ++i) {
            auto parts = assets.parseOBJ(paths[i], true);
            if (parts.isEmpty()) {
                qWarning() << "room load failed:" << paths[i];
                percent = -1;
                return;
            }
            scenes.append(std::move(parts));
            completed += weights[i];
            percent = int(50 * completed / total);
        }
    }
};

RoomManager::RoomManager(Stage3D *stage)
    : m_stage(stage)
    , m_doorSystem(stage)
{
}

RoomManager::~RoomManager()
{
    m_load.reset();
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

void RoomManager::buildRenderGraph()
{
    m_renderGraph.clear();
    int doorCount = 0;
    for (Door *door : m_doorSystem.doors()) {
        const QString &from = door->roomId();
        QString to;
        if (const PortalDef *portal = portalFor(room(from), door->markerId())) {
            to = portal->toRoom;
        } else if (door->hasColliderVolume()) {
            // 用固定门洞的法线探测两侧，不能用旋转中的门板。楼层整体旋转不改变同层连接。
            const Transform &opening = door->colliderTransform();
            const Vec3 offset = opening.rotation.row(2) * (5.f * m_def.scale);
            const Room *a = roomAt(opening.translation - offset);
            const Room *b = roomAt(opening.translation + offset);
            if (!a || !b || a == b || a->def.cell[2] != b->def.cell[2])
                continue; // 电梯、房内门、对侧未建模的门
            if (a->def.id == from) to = b->def.id;
            if (b->def.id == from) to = a->def.id;
        }
        if (to == from || !room(to)) continue;
        m_renderGraph[from].append({to, door});
        m_renderGraph[to].append({from, door});
        ++doorCount;
        // 读档会连续恢复多道门。只标脏，下一次提交前统一更新，不打断剧情机位。
        QObject::connect(door, &Door::stateChanged, door, [this] { m_renderRoomsDirty = true; });
    }
    for (int i = 0; i < m_def.verticalLinks.size(); ++i) {
        const auto &link = m_def.verticalLinks.at(i);
        if (!room(link.upper) || !room(link.lower)) continue;
        m_renderGraph[link.lower].append({link.upper, nullptr, i});
        m_renderGraph[link.upper].append({link.lower, nullptr, i});
    }
    qDebug() << "room graph: door/window links" << doorCount << "stairs" << m_def.verticalLinks.size();
}

QSet<QString> RoomManager::reachableRenderRooms(const QString &start) const
{
    auto blocked = [this](const QString &id, const QString &marker) {
        if (marker.isEmpty()) return false;
        for (const auto &b : m_blockers)
            if (b.room->def.id == id && b.marker == marker) return b.enabled;
        return false;
    };
    QSet<QString> seen{start};
    QStringList frontier{start};
    for (int hop = 0; hop < 2 && !frontier.isEmpty(); ++hop) {
        QStringList next;
        for (const QString &id : std::as_const(frontier)) {
            const auto it = m_renderGraph.constFind(id);
            if (it == m_renderGraph.cend()) continue;
            for (const RenderLink &edge : it.value()) {
                if (seen.contains(edge.to)) continue;
                if (edge.door) {
                    if (edge.door->isLocked() && edge.door->leafClosed()) continue;
                } else {
                    const auto &link = m_def.verticalLinks.at(edge.stairIndex);
                    if (!linkActive(link) || blocked(link.lower, link.lowerBlocker)
                        || blocked(link.upper, link.upperBlocker)) continue;
                }
                seen.insert(edge.to);
                next.append(edge.to);
            }
        }
        frontier = std::move(next);
    }
    return seen;
}

void RoomManager::refreshRenderRoomsIfNeeded()
{
    if (m_renderRoomsDirty && !m_renderRoomId.isEmpty())
        updateRenderRooms(m_renderRoomId);
}

void RoomManager::updateRenderRooms(const QString &currentRoomId)
{
    const bool moved = m_renderRoomId != currentRoomId;
    if (!moved && !m_renderRoomsDirty)
        return;
    m_renderRoomsDirty = false;
    m_renderRoomId = currentRoomId;

    Room *current = room(currentRoomId);
    if (current == nullptr) {
        // 不在任何房间时不裁掉房间，避免相机越界/调试时黑屏。
        m_renderRoomIds.clear();
        m_prefetchRooms.clear();
        for (Room *room : m_roomOrder) {
            room->setRenderVisible(true);
            room->boundaryRoot->setRenderVisible(true);
            m_renderRoomIds.push_back(room->def.id);
        }
        qWarning() << "render room fallback: current room not found:"
                   << currentRoomId;
        return;
    }

    const QSet<QString> visible = reachableRenderRooms(current->def.id);
    const QSet<QString> boundaries = boundaryRoomsFor(visible);
    const QSet<QString> prefetch = boundaries - visible;
    if (!moved && m_prefetchRooms == prefetch && visible.size() == m_renderRoomIds.size()
        && std::all_of(m_renderRoomIds.cbegin(), m_renderRoomIds.cend(),
                       [&](const QString &id) { return visible.contains(id); }))
        return;
    m_prefetchRooms = prefetch;
    m_renderRoomIds.clear();
    for (Room *room : m_roomOrder) {
        const bool enabled = visible.contains(room->def.id);
        room->setRenderVisible(enabled);
        room->boundaryRoot->setRenderVisible(boundaries.contains(room->def.id));
        if (enabled)
            m_renderRoomIds.push_back(room->def.id);
    }
    qDebug() << "render rooms for" << currentRoomId << ":" << m_renderRoomIds;
    syncTextureStreaming(moved);
}

// 门和挡板只从实际提交的房间扩展一跳。上下层即使位置重合，也必须有有效楼梯。
QSet<QString> RoomManager::boundaryRoomsFor(const QSet<QString> &submitted) const
{
    QSet<QString> result = submitted;
    for (const VerticalLinkDef &link : m_def.verticalLinks) {
        if (!linkActive(link))
            continue;
        if (submitted.contains(link.lower))
            result.insert(link.upper);
        if (submitted.contains(link.upper))
            result.insert(link.lower);
    }
    for (const Room *owner : m_roomOrder) {
        if (result.contains(owner->def.id))
            continue;
        for (const QString &id : submitted) {
            const Room *neighbor = room(id);
            if (neighbor && owner->def.cell[2] == neighbor->def.cell[2]
                && roomCellsManhattanAdjacent(owner->def, neighbor->def)) {
                result.insert(owner->def.id);
                break;
            }
        }
    }
    return result;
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

    QSet<QString> highRooms;
    for (const QString &id : m_renderRoomIds) {
        highRooms.insert(id);
        m_roomLastVisibleMs.insert(id, now);
    }
    const auto &prefetchRooms = m_prefetchRooms;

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
    if (m_stage && syncCurrentRoom)
        m_stage->waitForRenderIdle();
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

    // Android 可能还在渲染上一帧。定期检查只有实际淘汰材质时才需要等待。
    if (m_stage && !syncCurrentRoom) {
        const auto &materials = assetManager.getMaterials();
        for (int i = 0; i < int(materials.size()); ++i) {
            if (materials[i].streamable && materials[i].resident && !keepMats.contains(i)) {
                m_stage->waitForRenderIdle();
                break;
            }
        }
    }
    textureStreamer.updateResidentSet(highMats, prefetchMats, keepMats);
}

static QList<Mesh> staticMeshes(Room *room)
{
    return room->sceneRoot->forEach([](const MeshActor *actor) -> Mesh {
        return actor->isStatic ? actor->mesh : Mesh{};
    });
}

void RoomManager::rebuildStaticBVH(Room *room)
{
    if (room && room->sceneRoot)
        room->staticBVH = buildStaticBVHFromMeshes(staticMeshes(room));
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
    m_renderRoomsDirty = true;
    const QString collisionId = m_collisionRoomId;
    m_collisionRoomId.clear();
    if (!collisionId.isEmpty())
        updateCollisionRooms(collisionId);
}

void RoomManager::resetVerticalLinks()
{
    m_inactiveLinks.clear();
    for (const VerticalLinkDef &link : m_def.verticalLinks) {
        if (!link.initiallyActive && (!link.enableEvent.isEmpty() || !link.disableEvent.isEmpty()))
            m_inactiveLinks.insert(linkKey(link));
    }
    refreshRoomSets();
}

void RoomManager::bindLinkEvents()
{
    resetVerticalLinks();
    for (const VerticalLinkDef &link : m_def.verticalLinks) {
        if (link.enableEvent.isEmpty() && link.disableEvent.isEmpty())
            continue;
        const QString key = linkKey(link);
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

    syncStairBlockers();
    m_events.publish(QStringLiteral("floors.rotated"));
    qDebug() << "floors rotated:" << rotated;
}

Room *RoomManager::loadRoomScene(const RoomDef &def, const QList<ObjPart> &parts)
{
    GameObject *scene = m_stage->instantiateObj(parts, true);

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

    auto *root = new GameObject(room->boundaryRoot);
    root->setObjectName(marker.id);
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

// 魔方旋转后四东通往经理室，五东下方始终封闭。
bool RoomManager::eastPassageOpen() const
{
    return !m_floorsRotated && m_worldState && m_worldState->hasFact("event.puzzle_3e.solved");
}

void RoomManager::syncStairBlockers()
{
    setBlockerEnabled("room_2ecorridor", "2E_stairblock", !eastPassageOpen());
    const bool activated = m_worldState && m_worldState->hasFact("event.puzzle_4e.solved");
    setBlockerEnabled("room_4ecorridor", "4E_stairblock", !m_floorsRotated && !activated);
    setBlockerEnabled("room_5ecorridor", "5E_stairblock", m_floorsRotated);
    setBlockerEnabled("room_4ncorridor", "4N_stairblock", m_floorsRotated);
    setBlockerEnabled("room_5ncorridor", "5N_stairblock", m_floorsRotated);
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
        if (blocker.enabled != enabled)
            m_renderRoomsDirty = true;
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
            const PickupDef *pickup = findPickup(m_def, target.room->def.id, target.id);
            const bool hidden = pickup && !pickup->requiresFact.isEmpty()
                && !world.hasFact(pickup->requiresFact);
            target.collected = taken || hidden;
            if (target.sprite != nullptr)
                target.sprite->setRenderVisible(!target.collected);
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

void RoomManager::attachDoorSprites(Room *room, const RoomMarker &m, Door *door)
{
    // 门扇上的字跟随铰链，使用独立材质，不改共享门模型或开门交互。
    for (const PuzzleDef &def : m_def.puzzles) {
        if (def.room != room->def.id || def.config.value("attachToDoor") != m.id)
            continue;
        const QJsonArray offset = def.config.value("leafOffset").toArray();
        const QImage img = initialPuzzleSpriteImage(def);
        if (offset.size() != 3 || img.isNull() || def.marker == m.id) {
            qWarning() << "invalid door sprite:" << def.room << def.marker;
            continue;
        }
        const int material = textureStreamer.addSprite(img);
        if (material < 0)
            continue;
        room->streamableMaterialIds.insert(material);
        auto *sprite = spriteQuad(door, m_stage, m_def.scale, 1, 1, material);
        // 偏移从关门时的 PH 中心沿其三个轴计算。背面翻转横轴，避免字镜像。
        const float depth = float(offset[2].toDouble());
        const float side = depth < 0 ? -1.0f : 1.0f;
        const Vec3 pos = m.position + m.basisX * float(offset[0].toDouble())
                         + m.basisY * float(offset[1].toDouble()) + m.basisZ * depth;
        const Transform closed{pos * m_def.scale, Mat3(m.basisX * side, m.basisY, m.basisZ * side)};
        sprite->setTransform(closed * door->getTransform().inverseTransform());
        ensureInteractTarget(room, def.marker).sprite = sprite;
    }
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
            // 两个楼梯口在初始布局完全重合。复用四东 PH 的位置和尺寸，
            // 五东的盖板独立挂在不旋转的楼层，不依赖额外导出。
            if (m.id == QLatin1String("4E_stairblock")) {
                if (Room *upper = this->room("room_5ecorridor")) {
                    const Transform relative = room->getGlobalTransform()
                                             * upper->getGlobalTransform().inverseTransform();
                    RoomMarker cover = m;
                    cover.id = "5E_stairblock";
                    cover.position = m.position * relative.rotation + relative.translation / scale;
                    cover.basisX = m.basisX * relative.rotation;
                    cover.basisY = m.basisY * relative.rotation;
                    cover.basisZ = m.basisZ * relative.rotation;
                    createBlocker(upper, cover, *blocker);
                }
            }
            continue;
        }

        if (m.type == "SPR" || m.type == "DECAL") {
            MeshActor *sprite = createSpriteActor(room, m, roomDir, scale, m_stage,
                                                  roomCenter, m_def, m_itemDb);
            if (m.type == "DECAL")
                continue;
            // 缺贴图的 SPR 按约定隐藏：createSpriteActor 返回 nullptr，
            // 这里不建 InteractTarget，玩家不会瞄到隐形交互物。
            if (sprite != nullptr) {
                const TextSpriteDef *textSprite = findTextSprite(m_def, room->def.id, m.id);
                // 纯文字提示默认只显示，不创建交互目标；需要交互时在
                // textSprites 里显式写 interactive: true。
                if (textSprite == nullptr || textSprite->interactive) {
                    InteractTarget &target = ensureInteractTarget(room, m.id);
                    target.sprite = sprite;
                    if (textSprite != nullptr) {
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

                    attachDoorSprites(room, m, door);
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

bool RoomManager::beginBuilding(const QString &path, bool async)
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

    QStringList paths;
    for (const RoomDef &def : m_def.rooms)
        paths.append(QDir(m_dir).absoluteFilePath(def.scene));
    m_load = std::make_unique<BuildingLoad>();
    m_load->async = async;
    m_load->assets = std::move(assetManager);
    m_load->run([load = m_load.get(), paths] { load->parse(paths); });
    return true;
}

int RoomManager::advanceBuilding()
{
    auto &load = *m_load;
    if (!load.done)
        return std::max(0, load.percent.load());
    if (load.worker.joinable()) load.worker.join();
    const int count = int(m_def.rooms.size());
    // 进度按阶段加权：OBJ 50%，场景装配 5%，交互物 13%，机关 8%，
    // 碰撞树 16%，最后 8% 留给主窗口绑定、出生房间贴图和首帧。
    switch (load.phase) {
    case BuildingLoad::Parsing:
        assetManager = std::move(load.assets);
        if (load.percent < 0) {
            m_load.reset();
            return -1;
        }
        load.phase = BuildingLoad::Attaching;
        return 50;
    case BuildingLoad::Attaching: {
        const int i = load.next++;
        Room *r = loadRoomScene(m_def.rooms[i], load.scenes[i]);
        m_rooms.insert(r->def.id, r);
        m_roomOrder.push_back(r);
        if (load.next < count) return 50 + 5 * load.next / count;
        placeRooms();
        load.next = 0;
        load.phase = BuildingLoad::Objects;
        return 55;
    }
    case BuildingLoad::Objects: {
        Room *room = m_roomOrder[load.next++];
        createRoomObjects(room);
        // 门和拾取物也在同一束光内，保留各自的 alpha 裁剪等标志。
        if (room->def.flashlightOnly) {
            auto markDark = [](MeshActor *actor) {
                actor->shaderConfigOverride |= ShaderConfig::FlashlightSurface;
            };
            room->forEach(markDark);
            room->boundaryRoot->forEach(markDark);
        }
        if (load.next == count) load.phase = BuildingLoad::Puzzles;
        return 55 + 13 * load.next / count;
    }
    case BuildingLoad::Puzzles: {
        finishBuilding();
        // 静态碰撞使用世界坐标。只在主线程更新节点，后台不遍历 QObject 树。
        m_stage->syncSceneTransforms();
        std::vector<QList<Mesh>> meshes;
        for (Room *r : m_roomOrder)
            meshes.push_back(staticMeshes(r));
        load.phase = BuildingLoad::Collision;
        load.percent = 76;
        load.run([&load, rooms = std::move(meshes), count]() mutable {
            load.trees.reserve(count);
            for (int i = 0; i < count && !load.cancelled; ++i) {
                load.trees.push_back(buildStaticBVHFromMeshes(rooms[i]));
                rooms[i].clear();
                load.percent = 76 + 16 * (i + 1) / count;
            }
        });
        return 76;
    }
    case BuildingLoad::Collision:
        for (int i = 0; i < count; ++i)
            m_roomOrder[i]->staticBVH = std::move(load.trees[i]);
        m_collisionRoomId.clear();
        m_load.reset();
        return 100;
    }
    return -1;
}

void RoomManager::placeRooms()
{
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
        room->boundaryRoot = new GameObject(room->parent());
        room->boundaryRoot->setTransform(room->getTransform());
        const Vec3 wmin = roomSourceToWorld(room, room->localMin);
        const Vec3 wmax = roomSourceToWorld(room, room->localMax);
        qDebug() << "room world bounds:" << room->def.id
                 << wmin.to_string().c_str() << wmax.to_string().c_str();
    }

    qDebug() << "room grid cell size:" << cellSize.x << cellSize.y << cellSize.z
             << "rooms:" << m_roomOrder.size();
}

void RoomManager::finishBuilding()
{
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
    buildRenderGraph();
    m_doorSystem.bindStates(m_def.doorStates);
    bindConnections();
    bindLinkEvents();
    // 仅在暗线剧情确认进入下一轮时触发（_17_AnXian 第 9 段）。
    m_events.on("loop.advanced", [this] {
        if (!m_worldState)
            return;
        m_worldState->advanceLoop();
        auto *wall = findInteractableById("loopcount");
        if (wall && wall->puzzle)
            wall->puzzle->refreshWorldState();
    });
    m_events.on("puzzle_computer.solved", [this] {
        auto *cube = findInteractableById("puzzle_cube");
        if (cube && cube->puzzle)
            cube->puzzle->refreshWorldState();
    });
    m_events.on("puzzle_3e.solved", [this] { syncStairBlockers(); });
    m_events.on("puzzle_4e.solved", [this] { syncStairBlockers(); });
    syncStairBlockers();

    // 电流机关（405 面板）解开后给更衣室断电；只做这一次，直接按房间 id 挂。
    m_events.on(QStringLiteral("puzzle_electro.solved"), [this] {
        setRoomPowered(QStringLiteral("room_locker"), false);
    });
    // _6_End1 第 3 段在原地切换到暗线，保留本轮已经拾取的其它道具。
    m_events.on("story._6_End1:module_1.finished", [this] {
        if (m_worldState)
            applyInteractionFacts(*m_worldState);
    });
    if (m_worldState)
        applyInteractionFacts(*m_worldState);
    else
        setRoomPowered(QStringLiteral("room_locker"), true);

}

void RoomManager::resetPuzzles()
{
    resetVerticalLinks();
    for (InteractTarget &target : m_interactables)
        target.puzzle = nullptr;
    qDeleteAll(m_puzzles);
    m_puzzles.clear();
    createPuzzles(false);
}

void RoomManager::createPuzzles(bool adjustSprites)
{
    m_dynamicCodes.clear();

    // sharedWith 指向主入口的实例名。第二遍再绑定，配置顺序不影响存档键。
    QHash<QString, Puzzle *> owners;
    QList<QPair<InteractTarget *, QString>> aliases;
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

        // marker 只是占位；需要时按配置把世界 sprite 对到实际模型尺寸/表面。
        if (adjustSprites && target->sprite != nullptr) {
            if (def.spriteSize[0] > 0.0f || def.spriteSize[1] > 0.0f)
                resizeSpriteQuad(m_stage, target->sprite, def.spriteSize[0],
                                 def.spriteSize[1]);
            if (def.spriteOffset[0] != 0.0f || def.spriteOffset[1] != 0.0f
                || def.spriteOffset[2] != 0.0f)
                offsetSpriteQuad(target->sprite, def.spriteOffset, m_def.scale);
        }

        const float range = float(def.config.value("interactRange").toDouble());
        if (range > 0)
            target->maxInteractDistance = range * m_def.scale;
        const QString owner = def.config.value("sharedWith").toString();
        if (!owner.isEmpty()) {
            aliases.append({target, owner});
            continue;
        }
        Puzzle *puzzle = createPuzzle(def, target->sprite);
        if (puzzle == nullptr)
            continue;
        puzzle->setWorldState(m_worldState);
        const QString instance = def.config.value("instance").toString();
        if (instance.isEmpty())
            puzzle->applyWorldAppearance(target->sprite);
        else
            owners.insert(instance, puzzle);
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
    for (const auto &[target, owner] : aliases) {
        Puzzle *puzzle = owners.value(owner);
        if (!puzzle || !puzzle->bindSprite(target->id, target->sprite)) {
            qWarning() << "invalid shared puzzle marker:" << owner << target->id;
            continue;
        }
        target->puzzle = puzzle;
    }
    for (Puzzle *puzzle : owners) {
        puzzle->prepareSurfaces(m_stage);
        puzzle->refreshWorldState();
    }
}
