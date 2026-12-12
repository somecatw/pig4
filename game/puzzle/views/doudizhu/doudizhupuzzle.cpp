#include "doudizhupuzzle.h"
#include "doudizhuview.h"

#include "worldstate.h"

namespace {

int firstAlive(const bool *alive, int count)
{
    for (int i = 0; i < count; ++i) {
        if (alive[i])
            return i;
    }
    return -1;
}

} // namespace

DoudizhuPuzzle::DoudizhuPuzzle(const PuzzleDef &def, MeshActor *sprite,
                               QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_event(def.config.value(QStringLiteral("event"))
                  .toString(QStringLiteral("puzzle_doudizhu.solved")))
    , m_gearEvent(def.config.value(QStringLiteral("gearEvent"))
                      .toString(QStringLiteral("puzzle_5N.solved")))
    , m_prompt(def.config.value(QStringLiteral("prompt"))
                   .toString(QStringLiteral("打牌")))
{
    resetGame();
}

QString DoudizhuPuzzle::promptText(const QString &) const
{
    return m_prompt;
}

QString DoudizhuPuzzle::debugStateText() const
{
    if (m_result == 1)
        return QStringLiteral("Won");
    if (m_result == 2)
        return QStringLiteral("Lost");
    return m_hard ? QStringLiteral("Hard") : QStringLiteral("Easy");
}

void DoudizhuPuzzle::resetGame()
{
    for (int i = 0; i < Doudizhu::PlayerCardCount; ++i)
        m_playerAlive[i] = true;
    for (int i = 0; i < Doudizhu::ComputerCardCount; ++i)
        m_computerAlive[i] = true;
    m_hasLastPlay = false;
    m_lastPlayByPlayer = false;
    m_lastPlayCount = 0;
    m_lastPlayIndices[0] = m_lastPlayIndices[1] = -1;
    m_aiPassed = false;
    m_result = 0;
}

bool DoudizhuPuzzle::handFull() const
{
    for (int i = 0; i < Doudizhu::PlayerCardCount; ++i) {
        if (!m_playerAlive[i])
            return false;
    }
    return true;
}

bool DoudizhuPuzzle::gearUnlocked() const
{
    if (m_gearEvent.isEmpty() || worldState() == nullptr)
        return false;
    return worldState()->hasFact(QStringLiteral("event.") + m_gearEvent);
}

int DoudizhuPuzzle::aliveCount(const bool *alive, int count) const
{
    int n = 0;
    for (int i = 0; i < count; ++i) {
        if (alive[i])
            ++n;
    }
    return n;
}

int DoudizhuPuzzle::playerMax() const
{
    int best = 0;
    for (int i = 0; i < Doudizhu::PlayerCardCount; ++i) {
        if (m_playerAlive[i])
            best = qMax(best, Doudizhu::PlayerRanks[i]);
    }
    return best;
}

int DoudizhuPuzzle::computerMax() const
{
    int best = 0;
    for (int i = 0; i < Doudizhu::ComputerCardCount; ++i) {
        if (m_computerAlive[i])
            best = qMax(best, Doudizhu::ComputerRanks[i]);
    }
    return best;
}

int DoudizhuPuzzle::computerMaxIndex() const
{
    int best = -1;
    for (int i = 0; i < Doudizhu::ComputerCardCount; ++i) {
        if (!m_computerAlive[i])
            continue;
        if (best < 0 || Doudizhu::ComputerRanks[i] > Doudizhu::ComputerRanks[best])
            best = i;
    }
    return best;
}

// 原版 p_min：玩家手里“落单”的小牌数量（K 不算，对子完整不算）。
int DoudizhuPuzzle::playerMin() const
{
    int count = 0;
    for (int i = 0; i < Doudizhu::PlayerCardCount; ++i) {
        const int rank = Doudizhu::PlayerRanks[i];
        if (rank >= 13 || !m_playerAlive[i])
            continue;
        const bool left = i > 0
            && Doudizhu::PlayerRanks[i - 1] == rank && !m_playerAlive[i - 1];
        const bool right = i < Doudizhu::PlayerCardCount - 1
            && Doudizhu::PlayerRanks[i + 1] == rank && !m_playerAlive[i + 1];
        // 没有花色变体的牌（3）天生算单张。
        if (left || right || (i == 0))
            ++count;
    }
    return count;
}

int DoudizhuPuzzle::haveShuang(int index) const
{
    for (int j = 0; j < Doudizhu::ComputerCardCount; ++j) {
        if (j == index || !m_computerAlive[j])
            continue;
        if (Doudizhu::ComputerRanks[j] == Doudizhu::ComputerRanks[index])
            return j;
    }
    return -1;
}

DoudizhuPuzzle::AiPlay DoudizhuPuzzle::decideResponse(int playSize,
                                                      int playRank) const
{
    for (int i = 0; i < Doudizhu::ComputerCardCount; ++i) {
        if (!m_computerAlive[i])
            continue;
        const int rank = Doudizhu::ComputerRanks[i];
        const bool cond = (playSize == 1 || haveShuang(i) >= 0) && rank > playRank;
        if (!cond)
            continue;

        bool loc = false;
        int now0 = -1;
        if (playSize == 1) {
            if (m_hard && playerMin() == 1) {
                for (int j = 0; j < Doudizhu::ComputerCardCount; ++j) {
                    if (Doudizhu::ComputerRanks[j] == 8 && m_computerAlive[j]
                        && Doudizhu::ComputerRanks[j] > playRank) {
                        now0 = j;
                        loc = true;
                        break;
                    }
                }
            } else if (m_hard && playerMin() > 1) {
                for (int j = 0; j < Doudizhu::ComputerCardCount; ++j) {
                    if (Doudizhu::ComputerRanks[j] == 12 && m_computerAlive[j]
                        && Doudizhu::ComputerRanks[j] > playRank) {
                        now0 = j;
                        loc = true;
                        break;
                    }
                }
            } else if (!m_hard) {
                loc = true;
            }

            if (computerMax() > playerMax()) {
                loc = true;
                now0 = computerMaxIndex();
            } else if (aliveCount(m_computerAlive, Doudizhu::ComputerCardCount) == 1) {
                loc = true;
            }
        } else {
            loc = true;
        }

        if (!loc)
            continue;

        AiPlay out;
        if (now0 >= 0) {
            out.indices[0] = now0;
            out.count = 1;
        } else {
            out.indices[0] = i;
            out.count = 1;
            if (playSize == 2) {
                const int partner = haveShuang(i);
                if (partner >= 0) {
                    out.indices[1] = partner;
                    out.count = 2;
                }
            }
        }
        return out;
    }
    return {};
}

DoudizhuPuzzle::AiPlay DoudizhuPuzzle::decideLead() const
{
    AiPlay out;
    if (computerMax() > playerMax()) {
        out.indices[0] = computerMaxIndex();
        out.count = 1;
        return out;
    }
    if (aliveCount(m_computerAlive, Doudizhu::ComputerCardCount) == 1) {
        out.indices[0] = firstAlive(m_computerAlive, Doudizhu::ComputerCardCount);
        out.count = 1;
        return out;
    }
    if (m_computerAlive[1] && haveShuang(1) >= 0) {
        out.indices[0] = 1;
        out.indices[1] = 2;
        out.count = 2;
        return out;
    }
    out.indices[0] = firstAlive(m_computerAlive, Doudizhu::ComputerCardCount);
    out.count = 1;
    return out;
}

void DoudizhuPuzzle::applyAiPlay(const AiPlay &play)
{
    if (play.count <= 0)
        return;
    for (int k = 0; k < play.count; ++k) {
        const int index = play.indices[k];
        if (index >= 0 && index < Doudizhu::ComputerCardCount)
            m_computerAlive[index] = false;
    }
    QVector<int> indices;
    for (int k = 0; k < play.count; ++k)
        indices.append(play.indices[k]);
    setLastPlay(false, indices);
    if (aliveCount(m_computerAlive, Doudizhu::ComputerCardCount) == 0)
        m_result = 2;
}

void DoudizhuPuzzle::setLastPlay(bool byPlayer, const QVector<int> &indices)
{
    m_hasLastPlay = !indices.isEmpty();
    m_lastPlayByPlayer = byPlayer;
    m_lastPlayCount = qMin(2, indices.size());
    for (int k = 0; k < 2; ++k)
        m_lastPlayIndices[k] = k < m_lastPlayCount ? indices.at(k) : -1;
}

void DoudizhuPuzzle::clearLastPlay()
{
    m_hasLastPlay = false;
    m_lastPlayByPlayer = false;
    m_lastPlayCount = 0;
    m_lastPlayIndices[0] = m_lastPlayIndices[1] = -1;
}

bool DoudizhuPuzzle::validatePlay(const QVector<int> &indices,
                                  int *rankOut) const
{
    if (m_result != 0 || indices.isEmpty() || indices.size() > 2)
        return false;
    const int rank = Doudizhu::PlayerRanks[indices.first()];
    for (int index : indices) {
        if (index < 0 || index >= Doudizhu::PlayerCardCount
            || !m_playerAlive[index]) {
            return false;
        }
        if (Doudizhu::PlayerRanks[index] != rank)
            return false;
    }
    if (m_hasLastPlay && !m_lastPlayByPlayer) {
        if (indices.size() != m_lastPlayCount)
            return false;
        const int activeRank = Doudizhu::ComputerRanks[m_lastPlayIndices[0]];
        if (rank <= activeRank)
            return false;
    }
    if (rankOut != nullptr)
        *rankOut = rank;
    return true;
}

void DoudizhuPuzzle::playerPlay(const QVector<int> &indices, DoudizhuView *view)
{
    int rank = 0;
    if (!validatePlay(indices, &rank))
        return;

    m_aiPassed = false;
    for (int index : indices)
        m_playerAlive[index] = false;
    setLastPlay(true, indices);

    if (aliveCount(m_playerAlive, Doudizhu::PlayerCardCount) == 0) {
        m_result = 1;
        if (!m_event.isEmpty())
            emit eventPublished(m_event);
    } else {
        const AiPlay ai = decideResponse(indices.size(), rank);
        if (ai.count > 0)
            applyAiPlay(ai);
        else
            m_aiPassed = true;
    }

    pushState(view);
    if (view != nullptr)
        view->syncAppearance();
}

void DoudizhuPuzzle::playerPass(DoudizhuView *view)
{
    if (m_result != 0 || !m_hasLastPlay || m_lastPlayByPlayer)
        return;

    m_aiPassed = false;
    clearLastPlay();
    applyAiPlay(decideLead());

    pushState(view);
    if (view != nullptr)
        view->syncAppearance();
}

void DoudizhuPuzzle::setDifficulty(bool hard, DoudizhuView *view)
{
    if (m_result != 0 || !handFull() || !gearUnlocked())
        return;
    m_hard = hard;
    resetGame();
    pushState(view);
    if (view != nullptr)
        view->syncAppearance();
}

Doudizhu::Snapshot DoudizhuPuzzle::snapshot() const
{
    Doudizhu::Snapshot state;
    for (int i = 0; i < Doudizhu::PlayerCardCount; ++i)
        state.playerAlive[i] = m_playerAlive[i];
    for (int i = 0; i < Doudizhu::ComputerCardCount; ++i)
        state.computerAlive[i] = m_computerAlive[i];
    state.hasLastPlay = m_hasLastPlay;
    state.lastPlayByPlayer = m_lastPlayByPlayer;
    state.lastPlayCount = m_lastPlayCount;
    state.lastPlayIndices[0] = m_lastPlayIndices[0];
    state.lastPlayIndices[1] = m_lastPlayIndices[1];
    state.responding = m_hasLastPlay && !m_lastPlayByPlayer;
    state.activeSize = state.responding ? m_lastPlayCount : 0;
    state.activeRank = state.responding && m_lastPlayIndices[0] >= 0
        && m_lastPlayIndices[0] < Doudizhu::ComputerCardCount
        ? Doudizhu::ComputerRanks[m_lastPlayIndices[0]] : 0;
    state.aiPassed = m_aiPassed;
    state.gearUnlocked = gearUnlocked();
    state.hard = m_hard;
    state.result = m_result;
    return state;
}

void DoudizhuPuzzle::pushState(DoudizhuView *view) const
{
    if (view == nullptr)
        return;
    int playerMask = 0;
    for (int i = 0; i < Doudizhu::PlayerCardCount; ++i) {
        if (m_playerAlive[i])
            playerMask |= (1 << i);
    }
    int computerMask = 0;
    for (int i = 0; i < Doudizhu::ComputerCardCount; ++i) {
        if (m_computerAlive[i])
            computerMask |= (1 << i);
    }
    const Doudizhu::Snapshot state = snapshot();
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(DoudizhuViewEvents::State),
        {{QString::fromLatin1(DoudizhuViewEvents::PlayerAlive), playerMask},
         {QString::fromLatin1(DoudizhuViewEvents::ComputerAlive), computerMask},
         {QString::fromLatin1(DoudizhuViewEvents::HasLastPlay), m_hasLastPlay},
         {QString::fromLatin1(DoudizhuViewEvents::LastPlayByPlayer), m_lastPlayByPlayer},
         {QString::fromLatin1(DoudizhuViewEvents::LastPlayCount), m_lastPlayCount},
         {QString::fromLatin1(DoudizhuViewEvents::LastPlay0), m_lastPlayIndices[0]},
         {QString::fromLatin1(DoudizhuViewEvents::LastPlay1), m_lastPlayIndices[1]},
         {QString::fromLatin1(DoudizhuViewEvents::Responding), state.responding},
         {QString::fromLatin1(DoudizhuViewEvents::ActiveSize), state.activeSize},
         {QString::fromLatin1(DoudizhuViewEvents::ActiveRank), state.activeRank},
         {QString::fromLatin1(DoudizhuViewEvents::AiPassed), m_aiPassed},
         {QString::fromLatin1(DoudizhuViewEvents::GearUnlocked), state.gearUnlocked},
         {QString::fromLatin1(DoudizhuViewEvents::Hard), m_hard},
         {QString::fromLatin1(DoudizhuViewEvents::Result), m_result}}
    });
}

void DoudizhuPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(Doudizhu::tableImage(snapshot(), {}));
}

PuzzleView *DoudizhuPuzzle::createView(QWidget *parent)
{
    // 输了下次打开重新发牌；进行中和已获胜的牌局保留。
    if (m_result == 2)
        resetGame();

    auto *view = new DoudizhuView(parent);
    pushState(view);

    connect(view, &PuzzleView::viewEvent, this,
            [this, view](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(DoudizhuViewEvents::Play)) {
            QVector<int> indices;
            const QVariantList list = event.payload.value(
                QString::fromLatin1(DoudizhuViewEvents::Indices)).toList();
            for (const QVariant &value : list)
                indices.append(value.toInt());
            playerPlay(indices, view);
        } else if (event.type == QLatin1String(DoudizhuViewEvents::Pass)) {
            playerPass(view);
        } else if (event.type == QLatin1String(DoudizhuViewEvents::Difficulty)) {
            setDifficulty(event.payload.value(
                QString::fromLatin1(DoudizhuViewEvents::Hard), true).toBool(),
                view);
        }
    });
    return view;
}

QJsonObject DoudizhuPuzzle::saveState() const
{
    int playerMask = 0;
    for (int i = 0; i < Doudizhu::PlayerCardCount; ++i) {
        if (m_playerAlive[i])
            playerMask |= (1 << i);
    }
    int computerMask = 0;
    for (int i = 0; i < Doudizhu::ComputerCardCount; ++i) {
        if (m_computerAlive[i])
            computerMask |= (1 << i);
    }

    QJsonObject state;
    state.insert(QStringLiteral("playerAlive"), playerMask);
    state.insert(QStringLiteral("computerAlive"), computerMask);
    state.insert(QStringLiteral("hasLastPlay"), m_hasLastPlay);
    state.insert(QStringLiteral("lastPlayByPlayer"), m_lastPlayByPlayer);
    state.insert(QStringLiteral("lastPlayCount"), m_lastPlayCount);
    state.insert(QStringLiteral("lastPlay0"), m_lastPlayIndices[0]);
    state.insert(QStringLiteral("lastPlay1"), m_lastPlayIndices[1]);
    state.insert(QStringLiteral("aiPassed"), m_aiPassed);
    state.insert(QStringLiteral("hard"), m_hard);
    state.insert(QStringLiteral("result"), m_result);
    return state;
}

bool DoudizhuPuzzle::restoreState(const QJsonObject &state,
                                  QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();

    const int playerMask = state.value(QStringLiteral("playerAlive")).toInt(0);
    const int computerMask = state.value(QStringLiteral("computerAlive")).toInt(0);
    for (int i = 0; i < Doudizhu::PlayerCardCount; ++i)
        m_playerAlive[i] = (playerMask & (1 << i)) != 0;
    for (int i = 0; i < Doudizhu::ComputerCardCount; ++i)
        m_computerAlive[i] = (computerMask & (1 << i)) != 0;

    m_hasLastPlay = state.value(QStringLiteral("hasLastPlay")).toBool(false);
    m_lastPlayByPlayer = state.value(QStringLiteral("lastPlayByPlayer")).toBool(false);
    m_lastPlayCount = qBound(0, state.value(QStringLiteral("lastPlayCount")).toInt(0), 2);
    m_lastPlayIndices[0] = state.value(QStringLiteral("lastPlay0")).toInt(-1);
    m_lastPlayIndices[1] = state.value(QStringLiteral("lastPlay1")).toInt(-1);
    m_aiPassed = state.value(QStringLiteral("aiPassed")).toBool(false);
    m_hard = state.value(QStringLiteral("hard")).toBool(true);
    m_result = qBound(0, state.value(QStringLiteral("result")).toInt(0), 2);

    // 存档来自外部文件：桌面牌的索引必须落在对应手牌范围内。
    const int sideCount = m_lastPlayByPlayer
        ? Doudizhu::PlayerCardCount : Doudizhu::ComputerCardCount;
    bool lastPlayOk = !m_hasLastPlay || m_lastPlayCount == 0;
    if (m_hasLastPlay) {
        for (int k = 0; k < m_lastPlayCount; ++k) {
            if (m_lastPlayIndices[k] < 0 || m_lastPlayIndices[k] >= sideCount)
                lastPlayOk = false;
        }
    }
    if (!lastPlayOk)
        clearLastPlay();

    if (m_result == 1 && worldState() != nullptr && !m_event.isEmpty())
        worldState()->setFact(QStringLiteral("event.") + m_event);
    return true;
}
