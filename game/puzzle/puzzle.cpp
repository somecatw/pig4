#include "puzzle.h"

#include "assetmanager.h"
#include "gameobject.h"
#include "TV/tvpuzzle.h"
#include "chess/chesspuzzle.h"
#include "elevator/elevatorpuzzle.h"
#include "keypad/keypadart.h"
#include "keypad/keypadpuzzle.h"
#include "lab/labpuzzle.h"
#include "lifesong/lifesongpuzzle.h"
#include "password/passwordkeypadpuzzle.h"
#include "psw_pool/poolkeypadpuzzle.h"
#include "shard_pink/shardpinkpuzzle.h"

#include <QDebug>

namespace {

// 不可交互线索：只参与准星高亮，不显示 [F] 提示、不打开界面。
class CluePuzzle : public Puzzle
{
public:
    using Puzzle::Puzzle;
    QString promptText(const QString &) const override { return {}; }
    void interact(const QString &) override {}
    void debugActivate() override {}
};

} // namespace

Puzzle::Puzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : QObject(parent)
    , m_roomId(def.room)
    , m_markerId(def.marker)
    , m_kind(def.kind)
    , m_sprite(sprite)
    , m_highlight(def.config.value("highlight").toBool(true))
{
}

QString Puzzle::promptText(const QString &) const
{
    return QStringLiteral("查看 ") + m_markerId;
}

void Puzzle::interact(const QString &)
{
    emit openViewRequested();
}

void Puzzle::applyWorldAppearance(MeshActor *)
{
}

void Puzzle::refreshWorldState()
{
    applyWorldAppearance(m_sprite);
}

void Puzzle::setWorldTexture(const QImage &image)
{
    if (m_sprite == nullptr || image.isNull())
        return;

    // 2D 截图通常是预乘 alpha；纹理采样按普通 ARGB 处理，统一转一下。
    const QImage normalized = image.convertToFormat(QImage::Format_ARGB32);

    auto &materials = assetManager.getMaterials();
    if (m_worldMaterialID >= 0 && m_worldMaterialID < int(materials.size())) {
        materials[m_worldMaterialID].img = normalized;
        materials[m_worldMaterialID].updateImage();
    } else {
        m_worldMaterialID = assetManager.addMaterial(normalized, true);
        if (m_worldMaterialID < 0)
            return;
    }

    auto &meshes = assetManager.getMeshes();
    if (m_sprite->meshID >= meshes.size())
        return;

    meshes[m_sprite->meshID].materialID = ushort(m_worldMaterialID);
    m_sprite->mesh.materialID = ushort(m_worldMaterialID);
}

QImage initialPuzzleSpriteImage(const PuzzleDef &def)
{
    const QString &kind = def.kind;
    if (kind.compare(QStringLiteral("keypad"), Qt::CaseInsensitive) == 0)
        return keypadPuzzleImage();
    if (kind.compare(QStringLiteral("lab"), Qt::CaseInsensitive) == 0)
        return initialLabImage();
    if (kind.compare(QStringLiteral("lifesong"), Qt::CaseInsensitive) == 0)
        return initialLifesongImage();
    if (kind.compare(QStringLiteral("pool_keypad"), Qt::CaseInsensitive) == 0)
        return initialPoolKeypadImage();
    if (kind.compare(QStringLiteral("chess"), Qt::CaseInsensitive) == 0)
        return initialChessImage();
    if (kind.compare(QStringLiteral("tv"), Qt::CaseInsensitive) == 0)
        return initialTVImage();
    if (isPasswordKeypadKind(kind))
        return initialPasswordKeypadImage(def);
    if (kind.compare(QStringLiteral("elevator_panel"), Qt::CaseInsensitive) == 0)
        return initialElevatorPanelImage(def);
    if (kind.compare(QStringLiteral("elevator_call"), Qt::CaseInsensitive) == 0)
        return initialElevatorCallImage();
    if (kind.compare(QStringLiteral("shard_pink"), Qt::CaseInsensitive) == 0)
        return initialShardPinkImage(def);
    return {};
}

Puzzle *createPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    if (!def.config.value("interactive").toBool(true)
        || def.kind.compare(QStringLiteral("clue"), Qt::CaseInsensitive) == 0) {
        return new CluePuzzle(def, sprite);
    }
    const QString &kind = def.kind;
    if (kind.compare(QStringLiteral("keypad"), Qt::CaseInsensitive) == 0)
        return createKeypadPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("lab"), Qt::CaseInsensitive) == 0)
        return createLabPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("lifesong"), Qt::CaseInsensitive) == 0)
        return createLifesongPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("pool_keypad"), Qt::CaseInsensitive) == 0)
        return createPoolKeypadPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("chess"), Qt::CaseInsensitive) == 0)
        return createChessPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("tv"), Qt::CaseInsensitive) == 0)
        return createTVPuzzle(def, sprite);
    if (isPasswordKeypadKind(kind))
        return createPasswordKeypadPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("elevator_panel"), Qt::CaseInsensitive) == 0)
        return createElevatorPanelPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("elevator_call"), Qt::CaseInsensitive) == 0)
        return createElevatorCallPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("shard_pink"), Qt::CaseInsensitive) == 0)
        return createShardPinkPuzzle(def, sprite);

    qWarning() << "unknown puzzle kind:" << def.kind << def.marker;
    return nullptr;
}
