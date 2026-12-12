#include "colorboardpuzzle.h"
#include "colorboardart.h"

#include <QJsonArray>
#include <QRandomGenerator>

namespace
{

QList<QColor> shuffledColors()
{
    QList<QColor> colors = ColorBoardArt::palette();
    auto *rng = QRandomGenerator::global();
    for (int i = colors.size() - 1; i > 0; --i) {
        const int j = rng->bounded(i + 1);
        colors.swapItemsAt(i, j);
    }
    return colors;
}

QList<int> shuffledSlotDigits()
{
    QList<int> digits = ColorBoardArt::defaultSlotDigits();
    auto *rng = QRandomGenerator::global();
    for (int i = digits.size() - 1; i > 0; --i) {
        const int j = rng->bounded(i + 1);
        digits.swapItemsAt(i, j);
    }
    return digits;
}

QStringList toHexList(const QList<QColor> &colors)
{
    QStringList out;
    out.reserve(colors.size());
    for (const QColor &c : colors)
        out.append(c.name(QColor::HexRgb));
    return out;
}

} // namespace

ColorBoardPuzzle::ColorBoardPuzzle(const PuzzleDef &def, MeshActor *sprite,
                                   QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_colors(shuffledColors())
    , m_slotDigits(shuffledSlotDigits())
    , m_codeId(def.config.value("codeId").toString(QStringLiteral("6w_color_map")))
{
    setDisplay(true);
}

QString ColorBoardPuzzle::generateRandomPassword() const
{
    return toHexList(shuffledColors()).join(QLatin1Char(','));
}

void ColorBoardPuzzle::applyDynamicPassword(const QString &password)
{
    const QStringList parts = password.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() != ColorBoardArt::DigitCount)
        return;
    QList<QColor> parsed;
    parsed.reserve(ColorBoardArt::DigitCount);
    for (const QString &hex : parts) {
        const QColor c(hex);
        if (!c.isValid())
            return;
        parsed.append(c);
    }
    m_colors = parsed;
    applyWorldAppearance(m_sprite);
}

void ColorBoardPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(ColorBoardArt::panelImage(m_colors, m_slotDigits));
}

QJsonObject ColorBoardPuzzle::saveState() const
{
    QJsonObject state;
    QJsonArray arr;
    for (const QString &hex : toHexList(m_colors))
        arr.append(hex);
    state.insert(QStringLiteral("colors"), arr);
    QJsonArray slotsArr;
    for (int d : m_slotDigits)
        slotsArr.append(d);
    state.insert(QStringLiteral("slotDigits"), slotsArr);
    return state;
}

bool ColorBoardPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    if (state.contains(QStringLiteral("colors"))) {
        const QJsonValue v = state.value(QStringLiteral("colors"));
        if (!v.isArray()) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("6wcolor colors 不是数组。");
            return false;
        }
        QList<QColor> loaded;
        for (const QJsonValue &item : v.toArray()) {
            if (!item.isString())
                return false;
            const QColor c(item.toString());
            if (!c.isValid())
                return false;
            loaded.push_back(c);
        }
        if (loaded.size() == ColorBoardArt::DigitCount)
            m_colors = loaded;
    }
    if (state.contains(QStringLiteral("slotDigits"))) {
        const QJsonValue v = state.value(QStringLiteral("slotDigits"));
        if (!v.isArray()) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("6wcolor slotDigits 不是数组。");
            return false;
        }
        QList<int> loadedSlots;
        for (const QJsonValue &item : v.toArray()) {
            const int d = item.toInt(-1);
            if (d < 0 || d >= ColorBoardArt::DigitCount)
                return false;
            loadedSlots.push_back(d);
        }
        if (loadedSlots.size() == ColorBoardArt::DigitCount)
            m_slotDigits = loadedSlots;
    }
    applyWorldAppearance(m_sprite);
    return true;
}

QImage initialColorBoardImage()
{
    return ColorBoardArt::panelImage(ColorBoardArt::defaultDigitColors());
}

Puzzle *createColorBoardPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new ColorBoardPuzzle(def, sprite);
}
