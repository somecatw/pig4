#include "puzzle.h"

#include "assetmanager.h"
#include "texturestreamer.h"
#include "gameobject.h"
#include "TV/tvpuzzle.h"
#include "2w_rlud/rludpuzzle.h"
#include "4wcolor/fourcolorpuzzle.h"
#include "4wmoon/moonpuzzle.h"
#include "smileboy/smileboy.h"
#include "mahjong/mahjong.h"
#include "stairbattery/stairbattery.h"
#include "computer/computer.h"
#include "loopcount/loopcount.h"
#include "gas/gaspuzzle.h"
#include "hexagram/hexagram.h"
#include "portraits/portraits.h"
#include "deathsong/deathsong.h"
#include "eyechart/eyechart.h"
#include "billard/billardpuzzle.h"
#include "dartboard/dartboard.h"
#include "chess/chesspuzzle.h"
#include "cube/cubepuzzle.h"
#include "gym/gympuzzle.h"
#include "handprint/handprintpuzzle.h"
#include "6wcolor/colorboardpuzzle.h"
#include "study/studypuzzle.h"
#include "jiuqiao/jiuqiao.h"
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
    bindSprite(def.marker, sprite);
}

bool Puzzle::bindSprite(const QString &marker, MeshActor *actor)
{
    if (marker.isEmpty() || !actor || m_surfaces.contains(marker))
        return false;
    // createSpriteActor 已经为每张 SPR 建立了独立的可写材质。
    m_surfaces.insert(marker, {actor, int(actor->mesh.materialID)});
    return true;
}

void Puzzle::interactAt(const QString &marker, const QString &item)
{
    if (marker == m_markerId)
        interact(item);
    else if (targetableAt(marker) && m_surfaces.contains(marker))
        emit openViewRequested(marker);
}

void Puzzle::debugActivateAt(const QString &marker)
{
    if (marker == m_markerId)
        debugActivate();
    else
        interactAt(marker, {});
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
    setWorldTexture(m_markerId, image);
}

void Puzzle::setWorldTexture(const QString &marker, const QImage &image)
{
    const int id = m_surfaces.value(marker).materialId;
    auto &materials = assetManager.getMaterials();
    if (image.isNull() || id < 0 || id >= int(materials.size()))
        return;

    textureStreamer.updateSprite(id, image);
    setWorldMaterial(marker, id);
}

void Puzzle::setWorldFrame(std::function<QImage()> draw)
{
    const int id = m_surfaces.value(m_markerId).materialId;
    textureStreamer.updateSpriteFrame(id, std::move(draw));
    setWorldMaterial(m_markerId, id);
}

void Puzzle::setWorldMaterial(const QString &marker, int materialId)
{
    MeshActor *actor = sprite(marker);
    auto &meshes = assetManager.getMeshes();
    if (!actor || actor->meshID >= meshes.size() || materialId < 0)
        return;
    meshes[actor->meshID].materialID = ushort(materialId);
    actor->mesh.materialID = ushort(materialId);
}

QImage initialPuzzleSpriteImage(const PuzzleDef &def)
{
    const QString &kind = def.kind;
    if (kind == "dartboard")
        return initialDartboardImage();
    if (kind == "loop_count")
        return initialLoopCountImage();
    if (kind == QLatin1String("eyechart"))
        return initialEyeChartImage(def.marker);
    if (kind == QLatin1String("portrait_order"))
        return initialPortraitImage(def.marker);
    if (kind == "death_song")
        return initialDeathSongImage(def.marker);
    if (kind == QLatin1String("hexagram"))
        return initialHexagramImage(def.marker);
    if (kind == QLatin1String("stair_battery"))
        return initialStairBatteryImage(def);
    if (kind == "computer")
        return initialComputerImage();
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
    if (kind.compare(QStringLiteral("jiuqiao"), Qt::CaseInsensitive) == 0)
        return initialJiuqiaoImage();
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
    if (kind.compare(QStringLiteral("smileboy"), Qt::CaseInsensitive) == 0)
        return initialSmileBoyImage();
    if (kind.compare(QStringLiteral("mahjong"), Qt::CaseInsensitive) == 0)
        return initialMahjongImage();
    if (kind.compare(QStringLiteral("gas_rack"), Qt::CaseInsensitive) == 0)
        return GasPuzzle::rackImage(QStringLiteral("shotgun"));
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
    if (def.kind == "dartboard")
        return createDartboardPuzzle(def, sprite);
    if (def.kind == "loop_count")
        return createLoopCountPuzzle(def, sprite);
    if (def.kind == QLatin1String("eyechart"))
        return createEyeChartPuzzle(def, sprite);
    if (def.kind == QLatin1String("portrait_order"))
        return createPortraitPuzzle(def, sprite);
    if (def.kind == "death_song")
        return createDeathSongPuzzle(def, sprite);
    if (def.kind == QLatin1String("hexagram"))
        return createHexagramPuzzle(def, sprite);
    if (def.kind == QLatin1String("stair_battery"))
        return createStairBatteryPuzzle(def, sprite);
    if (def.kind == "computer")
        return createComputerPuzzle(def, sprite);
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
    if (kind.compare(QStringLiteral("jiuqiao"), Qt::CaseInsensitive) == 0)
        return createJiuqiaoPuzzle(def, sprite);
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
    if (kind.compare(QStringLiteral("smileboy"), Qt::CaseInsensitive) == 0)
        return createSmileBoyPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("mahjong"), Qt::CaseInsensitive) == 0)
        return createMahjongPuzzle(def, sprite);
    if (kind.compare(QStringLiteral("gas_rack"), Qt::CaseInsensitive) == 0)
        return new GasPuzzle(def, sprite);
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
