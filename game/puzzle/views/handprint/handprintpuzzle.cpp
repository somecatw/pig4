#include "handprintpuzzle.h"
#include "handprintart.h"
#include "room.h"

#include <QRandomGenerator>

namespace {

constexpr int LevelCount = 8;
// 档位 -> 手印中心离地高度（房间源单位）。层高 40、手印高 4，
// 最高档顶端 36，不会顶到天花板。沿用原作：0 档贴天花板，7 档贴地板。
constexpr float BaseHeight = 6.0f;
constexpr float LevelStep = 4.0f;

} // namespace

HandprintPuzzle::HandprintPuzzle(const PuzzleDef &def, MeshActor *sprite,
                                 QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_codeId(def.config.value("codeId").toString(QStringLiteral("handprint_levels")))
    , m_slot(def.config.value("slot").toInt(0))
    , m_seed(def.config.value("seed").toBool(false))
    , m_pinSlot(def.config.value("pinSlot").toInt(-1))
    , m_pinLevel(def.config.value("pinLevel").toInt(0))
{
    setDisplay(true);
    if (m_sprite == nullptr)
        return;

    m_base = m_sprite->getTransform();
    m_scale = m_sprite->getScale();
    const auto *room = dynamic_cast<const Room *>(m_sprite->parent());
    m_placeable = room != nullptr;
    if (m_placeable)
        m_floorY = room->localMin.y * m_scale;
}

QString HandprintPuzzle::generateRandomPassword() const
{
    if (!m_seed)
        return {};

    QList<int> levels;
    for (int i = 0; i < LevelCount; ++i)
        levels.append(i);
    auto *rng = QRandomGenerator::global();
    for (int i = levels.size() - 1; i > 0; --i)
        levels.swapItemsAt(i, int(rng->bounded(i + 1)));

    if (m_pinSlot >= 0 && m_pinSlot < LevelCount) {
        const int at = levels.indexOf(m_pinLevel);
        if (at >= 0)
            levels.swapItemsAt(m_pinSlot, at);
    }

    QString out;
    for (int level : levels)
        out.append(QChar(char16_t('0' + level)));
    return out;
}

void HandprintPuzzle::applyDynamicPassword(const QString &password)
{
    if (password.size() != LevelCount || m_slot < 0 || m_slot >= LevelCount)
        return;
    const int level = password.at(m_slot).digitValue();
    if (level < 0 || level >= LevelCount)
        return;
    m_level = level;
    placeAtLevel();
}

void HandprintPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    Q_UNUSED(sprite);
    placeAtLevel();
}

void HandprintPuzzle::placeAtLevel()
{
    if (!m_placeable || m_sprite == nullptr)
        return;
    Transform t = m_base;
    const float height = BaseHeight + LevelStep * float(LevelCount - 1 - m_level);
    t.translation.y = m_floorY + height * m_scale;
    m_sprite->setTransform(t);
}

QImage initialHandprintImage(const PuzzleDef &def)
{
    return HandprintArt::handImage(def.config.value("white").toBool(false));
}

Puzzle *createHandprintPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new HandprintPuzzle(def, sprite);
}
