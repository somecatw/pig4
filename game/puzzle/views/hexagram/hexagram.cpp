#include "hexagram.h"

#include "hexagramart.h"
#include "assetmanager.h"
#include "itemicons.h"
#include "roommanager.h"
#include "stage3d.h"
#include "texturestreamer.h"

#include <QJsonArray>
#include <QRandomGenerator>
#include <cmath>

namespace {
using HexagramArt::Cover;
const QString boardId = QStringLiteral("5W_RLUD");
const QString photoId = QStringLiteral("puzzle_cta_travel");
const QList<int> rooms = {301, 302, 303, 304, 401, 402, 403, 404};
const QList<int> photoOrder = {401, 403, 404, 302, 304, 402, 303};

// _12_Move 的三楼强制从 303 开始，四楼在同一个环上随机选起点。
const QList<int> boardOrders[] = {
    {303, 301, 302, 304}, {401, 402, 404, 403}, {402, 404, 403, 401},
    {404, 403, 401, 402}, {403, 401, 402, 404}
};

int randomVariant()
{
    const int roll = QRandomGenerator::global()->bounded(8);
    return roll < 4 ? 0 : roll - 3;
}

QString switchId(int room) { return QStringLiteral("hexagram%1").arg(room); }
int switchRoom(const QString &marker)
{
    constexpr auto prefix = QLatin1StringView("hexagram");
    return marker.startsWith(prefix) ? QStringView(marker).sliced(prefix.size()).toInt() : 0;
}

// 旋转的是共用网格的变换，贴图不逐帧重绘。和房间一起转动，且不参与准星查询。
class CeilingStar final : public MeshActor
{
public:
    CeilingStar(int mesh, Room *room, int off, int on)
        : MeshActor(mesh, false, room), offMaterial(off), onMaterial(on)
    {
        shaderConfigOverride = ShaderConfig::UseAlphaBitmap | ShaderConfig::DisableBackCulling;
        setRenderVisible(false);
    }

    void tick(float dt) override
    {
        if (isRenderVisible()) {
            // 元件 1038，30 fps，400 帧转一周。
            angle = std::fmod(angle + dt * (6.2831853f * 30 / 400), 6.2831853f);
            setTransform(Transform::rotateAroundAxis({0, 1, 0}, angle)
                         * Transform::translate(getTransform().translation));
        }
    }

    int offMaterial;
    int onMaterial;
    float angle = 0;
};

int createStarMesh(Stage3D *stage)
{
    const int material = textureStreamer.addSprite(ItemIcons::imageIcon(QStringLiteral("hexagram.png")));
    if (material < 0)
        return -1;
    Mesh mesh{};
    mesh.materialID = ushort(material);
    mesh.vertices = {
        {{-0.5f, 0, -0.5f}, {0, 0, 0}}, {{0.5f, 0, -0.5f}, {1, 0, 0}},
        {{0.5f, 0, 0.5f}, {1, 1, 0}}, {{-0.5f, 0, 0.5f}, {0, 1, 0}}
    };
    mesh.triangles = {{{0, 1, 2}, {}, mesh.materialID}, {{0, 2, 3}, {}, mesh.materialID}};
    return stage->addRuntimeMesh(mesh);
}

class HexagramPuzzle final : public Puzzle
{
public:
    using Puzzle::Puzzle;

    void prepareSurfaces(Stage3D *stage) override
    {
        int mesh = -1, off = -1, green = -1, blue = -1;
        for (int number : rooms) {
            MeshActor *button = sprite(switchId(number));
            auto *room = button ? dynamic_cast<Room *>(button->parent()) : nullptr;
            if (!room)
                continue;
            // resetPuzzles 只替换逻辑实例，复用原有场景对象和三种灯色。
            for (GameObject *child : room->children()) {
                if (auto *star = dynamic_cast<CeilingStar *>(child)) {
                    m_stars.insert(number, star);
                    break;
                }
            }
            if (m_stars.contains(number))
                continue;
            if (mesh < 0) {
                mesh = createStarMesh(stage);
                if (mesh < 0) {
                    qWarning() << "hexagram ceiling texture missing";
                    return;
                }
                off = textureStreamer.addSprite(HexagramArt::button(0));
                green = textureStreamer.addSprite(HexagramArt::button(3));
                blue = textureStreamer.addSprite(HexagramArt::button(4));
            }

            const float scale = button->getScale();
            const Transform &t = button->getTransform();
            Vec3 center = t.translation * (1.0f / scale) + t.rotation.row(2) * 14.0f;
            // 从家具上方寻找天花板下表面，不依赖额外的 PH 标记。
            center.y = room->localMax.y - 8.0f;
            const float dist = RoomManager::castRoomRay(room, center, {0, 1, 0}, 9.0f);
            if (dist >= 9.0f)
                qWarning() << "hexagram ceiling not found:" << room->def.id;
            center.y += (dist < 9.0f ? dist : 7.0f) - 0.08f;
            auto *star = new CeilingStar(mesh, room, off, number < 400 ? green : blue);
            // 任意一个使用共用贴图的房间仍在加载范围内时，都保留相应材质。
            room->streamableMaterialIds.insert(star->mesh.materialID);
            room->streamableMaterialIds.insert(star->offMaterial);
            room->streamableMaterialIds.insert(star->onMaterial);
            star->setObjectName(QStringLiteral("hexagram_ceiling"));
            star->setScale(scale * 21.0f);
            star->setTransform(Transform::translate(center * scale));
            m_stars.insert(number, star);
        }
    }

    bool targetableAt(const QString &marker) const override
    {
        if (!targetable() || !sprite(marker))
            return false;
        if (marker == boardId)
            return m_board == Cover::Available;
        if (marker == photoId)
            return m_photo == Cover::Available;
        return rooms.contains(switchRoom(marker));
    }

    QString promptAt(const QString &marker, const QString &) const override
    {
        if (marker == boardId || marker == photoId)
            return targetableAt(marker) ? QStringLiteral("取走碎片") : QString();
        return m_order.contains(switchRoom(marker)) ? QStringLiteral("关闭") : QStringLiteral("开启");
    }

    void debugActivate() override { interactAt(markerId(), {}); }
    void interact(const QString &item) override { interactAt(markerId(), item); }

    void interactAt(const QString &marker, const QString &) override
    {
        if (!targetableAt(marker))
            return;
        if (marker == boardId || marker == photoId)
            takeShard(marker);
        else
            toggle(switchRoom(marker));
    }

    void refreshWorldState() override
    {
        for (int room : rooms)
            updateSwitch(room);
        setWorldTexture(boardId, HexagramArt::board(m_variant, m_board));
        setWorldTexture(photoId, HexagramArt::photo(m_photo));
    }

    QJsonObject saveState() const override
    {
        QJsonArray order;
        for (int room : m_order)
            order.append(room);
        return {{"variant", m_variant}, {"order", order},
                {"board", int(m_board)}, {"photo", int(m_photo)}};
    }

    bool restoreState(const QJsonObject &state, QString *error) override
    {
        auto invalid = [error] {
            if (error)
                *error = QStringLiteral("六芒星机关存档状态非法。");
            return false;
        };
        if (state.isEmpty()) {
            m_variant = randomVariant();
            m_order.clear();
            m_board = m_photo = Cover::Closed;
            return true;
        }
        const int variant = state.value("variant").toInt(-1);
        const int board = state.value("board").toInt(-1);
        const int photo = state.value("photo").toInt(-1);
        if (variant < 0 || variant >= int(std::size(boardOrders))
            || board < 0 || board > int(Cover::Taken)
            || photo < 0 || photo > int(Cover::Taken) || !state.value("order").isArray())
            return invalid();
        QList<int> order;
        for (auto value : state.value("order").toArray()) {
            const int room = value.toInt();
            if (!rooms.contains(room) || order.contains(room))
                return invalid();
            order.append(room);
        }
        m_order = order;
        m_variant = variant;
        m_board = Cover(board);
        m_photo = Cover(photo);
        return true;
    }

private:
    void updateSwitch(int room)
    {
        const bool enabled = m_order.contains(room);
        if (CeilingStar *star = m_stars.value(room)) {
            star->setRenderVisible(enabled);
            setWorldMaterial(switchId(room), enabled ? star->onMaterial : star->offMaterial);
        } else {
            setWorldTexture(switchId(room), HexagramArt::button(enabled ? room / 100 : 0));
        }
    }

    void toggle(int room)
    {
        // 关闭只移除房号。再次打开时排到队尾，再判定两套顺序。
        if (m_order.removeOne(room)) {
            updateSwitch(room);
            return;
        }
        m_order.append(room);
        updateSwitch(room);

        auto matches = [this](const QList<int> &goal) {
            return m_order.size() >= goal.size() && m_order.last(goal.size()) == goal;
        };
        if (m_board == Cover::Closed && matches(boardOrders[m_variant])) {
            m_board = Cover::Available;
            setWorldTexture(boardId, HexagramArt::board(m_variant, m_board));
            emit eventPublished(QStringLiteral("hexagram.board.opened"));
        }
        if (m_photo == Cover::Closed && matches(photoOrder)) {
            m_photo = Cover::Available;
            setWorldTexture(photoId, HexagramArt::photo(m_photo));
            emit eventPublished(QStringLiteral("hexagram.photo.opened"));
        }
    }

    void takeShard(const QString &marker)
    {
        const bool photo = marker == photoId;
        Cover &cover = photo ? m_photo : m_board;
        cover = Cover::Taken;
        const QImage image = photo ? HexagramArt::photo(cover) : HexagramArt::board(m_variant, cover);
        setWorldTexture(marker, image);
        emit itemGranted(photo ? QStringLiteral("shard_green") : QStringLiteral("shard_sky_blue"));
        emit noticeRequested(photo ? QStringLiteral("获得绿色碎片。") : QStringLiteral("获得天蓝色碎片。"));
    }

    int m_variant = randomVariant();
    QList<int> m_order;
    Cover m_board = Cover::Closed;
    Cover m_photo = Cover::Closed;
    QHash<int, CeilingStar *> m_stars;
};
}

QImage initialHexagramImage(const QString &marker)
{
    // 只用于创建网格，绑定完十个入口后按实际局面绘制。
    QImage placeholder(marker == boardId ? QSize(250, 227) :
                       marker == photoId ? QSize(200, 346) : QSize(3, 4), QImage::Format_ARGB32);
    placeholder.fill(Qt::transparent);
    return placeholder;
}

Puzzle *createHexagramPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new HexagramPuzzle(def, sprite);
}
