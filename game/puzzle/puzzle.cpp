#include "puzzle.h"

#include "assetmanager.h"
#include "gameobject.h"
#include "TV/tvpuzzle.h"
#include "2w_rlud/rludpuzzle.h"
#include "4wcolor/fourcolorpuzzle.h"
#include "4wmoon/moonpuzzle.h"
#include "billard/billardpuzzle.h"
#include "chess/chesspuzzle.h"
#include "cube/cubepuzzle.h"
#include "gym/gympuzzle.h"
#include "handprint/handprintpuzzle.h"
#include "6wcolor/colorboardpuzzle.h"
#include "study/studypuzzle.h"
#include "elevator/elevatorpuzzle.h"
#include "electro/electroart.h"
#include "electro/electropuzzle.h"
#include "doudizhu/doudizhuart.h"
#include "doudizhu/doudizhupuzzle.h"
#include "news/newsart.h"
#include "news/newspuzzle.h"
#include "keypad/keypadart.h"
#include "keypad/keypadpuzzle.h"
#include "lab/labpuzzle.h"
#include "lifesong/lifesongpuzzle.h"
#include "password/passwordkeypadpuzzle.h"
#include "psw_pool/poolkeypadpuzzle.h"
#include "shard_pink/shardpinkpuzzle.h"

#include <QDebug>

namespace {

// 不可交互线索：准星能指到并高亮，但不显示 [F]、不打开界面。
// 墙上只看不指的牌子用 display，不要走这里——这里会丢掉具体子类。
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
    , m_display(def.config.value("display").toBool(false))
{
}

QString Puzzle::promptText(const QString &) const
{
    if (m_display)
        return {};
    return QStringLiteral("查看 ") + m_markerId;
}

void Puzzle::interact(const QString &)
{
    if (m_display)
        return;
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
        return initialLabImage(def);
    if (kind.compare(QStringLiteral("lifesong"), Qt::CaseInsensitive) == 0)
        return initialLifesongImage();
    if (kind.compare(QStringLiteral("pool_keypad"), Qt::CaseInsensitive) == 0)
        return initialPoolKeypadImage();
    if (kind.compare(QStringLiteral("chess"), Qt::CaseInsensitive) == 0)
        return initialChessImage();
    if (kind.compare(QStringLiteral("tv"), Qt::CaseInsensitive) == 0)
        return initialTVImage();
    if (kind.compare(QStringLiteral("billard"), Qt::CaseInsensitive) == 0)
        return initialBillardImage();
    if (kind.compare(QStringLiteral("study"), Qt::CaseInsensitive) == 0)
        return initialStudyImage();
    if (kind.compare(QStringLiteral("gym"), Qt::CaseInsensitive) == 0)
        return initialGymImage();
    if (kind.compare(QStringLiteral("6wcolor"), Qt::CaseInsensitive) == 0)
        return initialColorBoardImage();
    if (kind.compare(QStringLiteral("4wcolor"), Qt::CaseInsensitive) == 0)
        return initialFourColorImage();
    if (kind.compare(QStringLiteral("2w_rlud"), Qt::CaseInsensitive) == 0)
        return initialRludImage();
    if (kind.compare(QStringLiteral("4wmoon"), Qt::CaseInsensitive) == 0)
        return initialMoonImage();
    if (isPasswordKeypadKind(kind))
        return initialPasswordKeypadImage(def);
    if (kind.compare(QStringLiteral("elevator_panel"), Qt::CaseInsensitive) == 0)
        return initialElevatorPanelImage(def);
    if (kind.compare(QStringLiteral("elevator_call"), Qt::CaseInsensitive) == 0)
        return initialElevatorCallImage();
    if (kind.compare(QStringLiteral("shard_pink"), Qt::CaseInsensitive) == 0)
        return initialShardPinkImage(def);
    if (kind.compare(QStringLiteral("handprint"), Qt::CaseInsensitive) == 0)
        return initialHandprintImage(def);
    if (kind.compare(QStringLiteral("electro"), Qt::CaseInsensitive) == 0)
        return ElectroArt::panelImage(0);
    if (kind.compare(QStringLiteral("electro_clue"), Qt::CaseInsensitive) == 0)
        return ElectroArt::clueImage(QString());
    if (kind.compare(QStringLiteral("doudizhu"), Qt::CaseInsensitive) == 0)
        return Doudizhu::tableImage(Doudizhu::initialState(), {});
    if (kind.compare(QStringLiteral("news"), Qt::CaseInsensitive) == 0)
        return News::panelImage(0, false, {});
    if (kind.compare(QStringLiteral("cube"), Qt::CaseInsensitive) == 0)
        return initialCubeImage();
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
    if (kind.compare(QStringLiteral("billard"), Qt::CaseInsensitive) == 0)
        return createBillardPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("study"), Qt::CaseInsensitive) == 0)
        return createStudyPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("gym"), Qt::CaseInsensitive) == 0)
        return createGymPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("6wcolor"), Qt::CaseInsensitive) == 0)
        return createColorBoardPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("4wcolor"), Qt::CaseInsensitive) == 0)
        return createFourColorPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("2w_rlud"), Qt::CaseInsensitive) == 0)
        return createRludPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("4wmoon"), Qt::CaseInsensitive) == 0)
        return createMoonPuzzle(def, sprite);
    if (isPasswordKeypadKind(kind))
        return createPasswordKeypadPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("elevator_panel"), Qt::CaseInsensitive) == 0)
        return createElevatorPanelPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("elevator_call"), Qt::CaseInsensitive) == 0)
        return createElevatorCallPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("shard_pink"), Qt::CaseInsensitive) == 0)
        return createShardPinkPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("handprint"), Qt::CaseInsensitive) == 0)
        return createHandprintPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("electro"), Qt::CaseInsensitive) == 0)
        return new ElectroPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("electro_clue"), Qt::CaseInsensitive) == 0)
        return new ElectroCluePuzzle(def, sprite);
    if (kind.compare(QStringLiteral("doudizhu"), Qt::CaseInsensitive) == 0)
        return new DoudizhuPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("news"), Qt::CaseInsensitive) == 0)
        return new NewsPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("cube"), Qt::CaseInsensitive) == 0)
        return createCubePuzzle(def, sprite);

    qWarning() << "unknown puzzle kind:" << def.kind << def.marker;
    return nullptr;
}
