#include "billardpuzzle.h"
#include "billardart.h"
#include "billardview.h"

#include <QJsonArray>
#include <QRandomGenerator>

namespace
{
QStringList defaultWords()
{
    return {
        QStringLiteral("fire"),
        QStringLiteral("cyan"),
        QStringLiteral("pink"),
        QStringLiteral("blue"),
    };
}

QStringList shuffledWords()
{
    QStringList words = defaultWords();
    auto *rng = QRandomGenerator::global();
    for (int i = words.size() - 1; i > 0; --i) {
        const int j = rng->bounded(i + 1);
        words.swapItemsAt(i, j);
    }
    return words;
}
} // namespace

BillardPuzzle::BillardPuzzle(const PuzzleDef &def, MeshActor *sprite,
                             QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_words(shuffledWords())
    , m_codeId(def.config.value("codeId").toString(QStringLiteral("billard_words")))
    , m_prompt(def.config.value("prompt").toString(QStringLiteral("交互")))
{
}

QString BillardPuzzle::generateRandomPassword() const
{
    return shuffledWords().join(QLatin1Char(','));
}

void BillardPuzzle::applyDynamicPassword(const QString &password)
{
    const QStringList parts = password.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() != BillardArt::GridSize)
        return;
    m_words = parts;
    applyWorldAppearance(m_sprite);
}

PuzzleView *BillardPuzzle::createView(QWidget *parent)
{
    auto *view = new BillardPuzzleView(parent);
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(BillardViewEvents::SetWords),
        {{QString::fromLatin1(BillardViewEvents::Words), m_words}}
    });
    return view;
}

void BillardPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(BillardArt::panelImage(m_words));
}

QJsonObject BillardPuzzle::saveState() const
{
    QJsonObject state;
    QJsonArray arr;
    for (const QString &w : m_words)
        arr.append(w);
    state.insert(QStringLiteral("words"), arr);
    return state;
}

bool BillardPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    if (!state.contains(QStringLiteral("words")))
        return true;
    const QJsonValue v = state.value(QStringLiteral("words"));
    if (!v.isArray()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("billard words 不是数组。");
        return false;
    }
    QStringList loaded;
    for (const QJsonValue &item : v.toArray()) {
        if (!item.isString())
            return false;
        loaded.push_back(item.toString());
    }
    if (loaded.size() == BillardArt::GridSize) {
        m_words = loaded;
        applyWorldAppearance(m_sprite);
    }
    return true;
}

QImage initialBillardImage()
{
    return BillardArt::panelImage(defaultWords());
}

Puzzle *createBillardPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new BillardPuzzle(def, sprite);
}
