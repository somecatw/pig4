#include "electropuzzle.h"
#include "electroart.h"
#include "electropanelview.h"

#include "worldstate.h"

#include <QRandomGenerator>

namespace {

bool isPattern(const QString &text)
{
    if (text.size() != 8)
        return false;
    for (const QChar ch : text) {
        if (ch != QLatin1Char('0') && ch != QLatin1Char('1'))
            return false;
    }
    return true;
}

} // namespace

ElectroPuzzle::ElectroPuzzle(const PuzzleDef &def, MeshActor *sprite,
                             QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_codeId(def.config.value(QStringLiteral("codeId"))
                   .toString(QStringLiteral("electro_pattern")))
    , m_event(def.config.value(QStringLiteral("event"))
                  .toString(QStringLiteral("puzzle_electro.solved")))
    , m_prompt(def.config.value(QStringLiteral("prompt"))
                   .toString(QStringLiteral("操作")))
{
}

QString ElectroPuzzle::promptText(const QString &) const
{
    return m_prompt;
}

QString ElectroPuzzle::debugStateText() const
{
    if (m_solved)
        return QStringLiteral("Solved");
    return QString::number(m_bits, 2).rightJustified(8, QLatin1Char('0'));
}

QString ElectroPuzzle::codeId() const
{
    return m_codeId;
}

QString ElectroPuzzle::generateRandomPassword() const
{
    QString pattern;
    pattern.reserve(8);
    auto *rng = QRandomGenerator::global();
    for (int i = 0; i < 8; ++i)
        pattern.append(rng->bounded(2) ? QLatin1Char('1') : QLatin1Char('0'));
    return pattern;
}

void ElectroPuzzle::applyDynamicPassword(const QString &password)
{
    if (!isPattern(password))
        return;
    m_solution = password;

    // 初始灯态由密码决定时才生成，保证开局不会恰好等于答案。
    if (!m_initialized) {
        const int solution = solutionBits();
        auto *rng = QRandomGenerator::global();
        int bits = rng->bounded(256);
        while (bits == solution)
            bits = rng->bounded(256);
        m_bits = bits;
        m_initialized = true;
    }
    applyWorldAppearance(m_sprite);
}

int ElectroPuzzle::solutionBits() const
{
    int bits = 0;
    for (int i = 0; i < m_solution.size(); ++i) {
        if (m_solution.at(i) == QLatin1Char('1'))
            bits |= (1 << i);
    }
    return bits;
}

void ElectroPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(ElectroArt::panelImage(m_bits));
}

void ElectroPuzzle::pushViewState(ElectroPanelView *view) const
{
    if (view == nullptr)
        return;
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(ElectroPanelViewEvents::State),
        {{QString::fromLatin1(ElectroPanelViewEvents::Bits), m_bits},
         {QString::fromLatin1(ElectroPanelViewEvents::Solved), m_solved}}
    });
}

PuzzleView *ElectroPuzzle::createView(QWidget *parent)
{
    auto *view = new ElectroPanelView(parent);
    pushViewState(view);

    connect(view, &PuzzleView::viewEvent, this,
            [this, view](const PuzzleViewEvent &event) {
        if (m_solved
            || event.type != QLatin1String(ElectroPanelViewEvents::Toggle)) {
            return;
        }
        const int index = event.payload.value(
            QString::fromLatin1(ElectroPanelViewEvents::Index), -1).toInt();
        if (index < 0 || index >= 8)
            return;

        m_bits ^= (1 << index);
        m_solved = m_initialized && m_solution.size() == 8
                && m_bits == solutionBits();
        pushViewState(view);
        view->syncAppearance();

        if (m_solved) {
            if (!m_event.isEmpty())
                emit eventPublished(m_event);
            // emit noticeRequested(QStringLiteral("电流中断了。"));
        }
    });
    return view;
}

QJsonObject ElectroPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("bits"), m_bits);
    state.insert(QStringLiteral("initialized"), m_initialized);
    state.insert(QStringLiteral("solved"), m_solved);
    if (!m_solution.isEmpty())
        state.insert(QStringLiteral("solution"), m_solution);
    return state;
}

bool ElectroPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    m_bits = state.value(QStringLiteral("bits")).toInt(0) & 0xff;
    m_initialized = state.value(QStringLiteral("initialized")).toBool(false);
    m_solved = state.value(QStringLiteral("solved")).toBool(false);
    const QString solution = state.value(QStringLiteral("solution")).toString();
    if (isPattern(solution))
        m_solution = solution;

    // 旧档没有 event.* 事实时补齐，保证更衣室的电光门槛一致。
    if (m_solved && worldState() != nullptr)
        worldState()->setFact(QStringLiteral("event.") + m_event);
    return true;
}

ElectroCluePuzzle::ElectroCluePuzzle(const PuzzleDef &def, MeshActor *sprite,
                                     QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_codeId(def.config.value(QStringLiteral("codeId"))
                   .toString(QStringLiteral("electro_pattern")))
{
    // 墙上的线索只看不点：不参与准星，也没有操作界面。
    setDisplay(true);
}

void ElectroCluePuzzle::applyDynamicPassword(const QString &password)
{
    if (!isPattern(password))
        return;
    m_pattern = password;
    applyWorldAppearance(m_sprite);
}

void ElectroCluePuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(ElectroArt::clueImage(m_pattern));
}

QJsonObject ElectroCluePuzzle::saveState() const
{
    QJsonObject state;
    if (!m_pattern.isEmpty())
        state.insert(QStringLiteral("pattern"), m_pattern);
    return state;
}

bool ElectroCluePuzzle::restoreState(const QJsonObject &state,
                                     QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    const QString pattern = state.value(QStringLiteral("pattern")).toString();
    if (isPattern(pattern))
        m_pattern = pattern;
    return true;
}
