#include "cubepuzzle.h"

#include "cubeart.h"
#include "cubeview.h"
#include "dynamiccodes.h"
#include "worldstate.h"
#include "computer/computer.h"

#include <QDebug>
#include <QJsonArray>
#include <QRandomGenerator>

namespace {

constexpr int ButtonCount = CubeArt::ButtonCount;
constexpr int LevelCount = 8;

// 九宫格按键 -> 手印密码槽位。按键按阅读顺序排成三楼平面九宫格，
// 中间那格是动力室（画的是手）：
//   [0] 301   [1] 北走廊  [2] 302
//   [3] 303    (手)       [4] 304
//   [5] 西走廊 [6] 305    [7] 东走廊
QVector<int> readSlots(const QJsonObject &config)
{
    QVector<int> table = {0, 7, 6, 1, 5, 2, 3, 4};
    const QJsonArray array = config.value(QStringLiteral("slots")).toArray();
    if (array.size() == ButtonCount) {
        for (int i = 0; i < ButtonCount; ++i)
            table[i] = array.at(i).toInt(table.at(i));
    }
    return table;
}

} // namespace

CubePuzzle::CubePuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_codeId(def.config.value(QStringLiteral("codeId")).toString(
          QStringLiteral("cube_order")))
    , m_levelsCodeId(def.config.value(QStringLiteral("levelsCodeId")).toString(
          QStringLiteral("handprint_levels")))
    , m_turnedEvent(def.config.value(QStringLiteral("turnedEvent")).toString(
          QStringLiteral("cube.turned")))
    , m_resetEvent(def.config.value(QStringLiteral("resetEvent")).toString(
          QStringLiteral("cube.reset")))
    , m_prompt(def.config.value(QStringLiteral("prompt")).toString(
          QStringLiteral("操作魔方")))
    , m_wrongText(def.config.value(QStringLiteral("wrongText")).toString(
          QStringLiteral("密码错误。")))
    , m_slots(readSlots(def.config))
    , m_levels(QVector<int>(ButtonCount, -1))
{
}

QString CubePuzzle::debugStateText() const
{
    if (locked())
        return QStringLiteral("Locked");
    switch (m_stage) {
    case Turn:  return QStringLiteral("Solved");
    case Reset: return QStringLiteral("Solved, rotated");
    default:    return QString();
    }
}

QString CubePuzzle::generateRandomPassword() const
{
    return QString::number(QRandomGenerator::global()->bounded(2));
}

void CubePuzzle::applyDynamicPassword(const QString &password)
{
    if (password.isEmpty())
        return;
    m_reverse = password.at(0) == QLatin1Char('1');
    if (m_stage == Grid && m_sequence.isEmpty())
        resetSequence();
}

void CubePuzzle::applyLevels(const QString &code)
{
    for (int i = 0; i < ButtonCount; ++i) {
        const int slot = m_slots.at(i);
        m_levels[i] = (slot >= 0 && slot < code.size())
            ? code.at(slot).digitValue() : -1;
    }
    if (m_stage == Grid && m_sequence.isEmpty())
        resetSequence();
    applyWorldAppearance(m_sprite);
}

void CubePuzzle::bindDynamicCodes(const DynamicCodeRegistry *codes)
{
    if (codes == nullptr)
        return;

    const auto sync = [this, codes] {
        const QString code = codes->code(m_levelsCodeId);
        if (!code.isEmpty())
            applyLevels(code);
    };
    if (codes->code(m_levelsCodeId).isEmpty()) {
        qWarning() << "cube puzzle: missing dynamic code" << m_levelsCodeId;
    }
    sync();
    connect(codes, &DynamicCodeRegistry::codesChanged, this, sync);
}

void CubePuzzle::resetSequence()
{
    m_sequence.clear();
    const int first = m_reverse ? LevelCount - 1 : 0;
    for (int i = 0; i < ButtonCount; ++i) {
        if (m_levels.at(i) == first) {
            m_sequence.append(first);
            break;
        }
    }
}

bool CubePuzzle::isPressed(int button) const
{
    return button >= 0 && button < m_levels.size()
        && m_sequence.contains(m_levels.at(button));
}

QString CubePuzzle::sequenceText() const
{
    QString out;
    out.reserve(m_sequence.size());
    for (int level : m_sequence)
        out.append(QChar(QLatin1Char('0').unicode() + level));
    return out;
}

void CubePuzzle::handleCell(int button)
{
    if (m_stage != Grid || button < 0 || button >= ButtonCount)
        return;
    if (m_levels.at(button) < 0 || isPressed(button))
        return;

    m_sequence.append(m_levels.at(button));
    const QString target = m_reverse ? QStringLiteral("76543210")
                                     : QStringLiteral("01234567");
    if (sequenceText() == target) {
        m_stage = Turn;
        emit eventPublished(QStringLiteral("cube.solved"));
        sendState();
        return;
    }
    if (m_sequence.size() == ButtonCount) {
        resetSequence();
        sendState();
        showFeedback(m_wrongText);
        return;
    }
    sendState();
}

void CubePuzzle::handleOk()
{
    if (m_stage == Turn) {
        m_stage = Reset;
        if (!m_turnedEvent.isEmpty())
            emit eventPublished(m_turnedEvent);
    } else if (m_stage == Reset) {
        m_stage = Turn;
        if (!m_resetEvent.isEmpty())
            emit eventPublished(m_resetEvent);
    } else {
        return;
    }
    sendState();
}

void CubePuzzle::sendState()
{
    if (m_view != nullptr) {
        QVariantList pressed;
        pressed.reserve(ButtonCount);
        for (int i = 0; i < ButtonCount; ++i)
            pressed.push_back(isPressed(i));
        m_view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(CubeViewEvents::SetState),
            {{QString::fromLatin1(CubeViewEvents::Stage), m_stage},
             {QString::fromLatin1(CubeViewEvents::Pressed), pressed}}
        });
    }
    applyWorldAppearance(m_sprite);
}

void CubePuzzle::showFeedback(const QString &text, int durationMs)
{
    if (m_view == nullptr)
        return;
    m_view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(CubeViewEvents::Feedback),
        {{QString::fromLatin1(CubeViewEvents::Text), text},
         {QString::fromLatin1(CubeViewEvents::DurationMs), durationMs}}
    });
}

bool CubePuzzle::locked() const
{
    return worldState() && worldState()->hasFact("event.puzzle_computer.solved");
}

PuzzleView *CubePuzzle::createView(QWidget *parent)
{
    if (locked())
        return createSecurityWarningView(parent);
    auto *view = new CubeView(parent);
    m_view = view;

    connect(view, &PuzzleView::viewEvent, this,
            [this](const PuzzleViewEvent &event) {
        if (locked())
            return;
        if (event.type == QLatin1String(CubeViewEvents::Cell)) {
            bool ok = false;
            const int button = event.payload.value(
                QString::fromLatin1(CubeViewEvents::Index)).toInt(&ok);
            if (ok)
                handleCell(button);
            return;
        }
        if (event.type == QLatin1String(CubeViewEvents::Ok))
            handleOk();
    });
    connect(view, &QObject::destroyed, this, [this, view] {
        if (m_view == view)
            m_view = nullptr;
    });

    sendState();
    return view;
}

void CubePuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;

    if (locked()) {
        setWorldTexture(securityWarningImage());
        return;
    }
    QVector<bool> pressed;
    pressed.reserve(ButtonCount);
    for (int i = 0; i < ButtonCount; ++i)
        pressed.push_back(isPressed(i));
    setWorldTexture(m_stage == Grid ? CubeArt::gridImage(pressed)
                                    : CubeArt::panelImage(m_stage == Reset));
}

void CubePuzzle::refreshWorldState()
{
    if (locked())
        m_stage = Turn;
    applyWorldAppearance(m_sprite);
    // 读档时楼层旋转状态跟着 stage 走；事件在玩家落位之前触发。
    const QString event = m_stage == Reset ? m_turnedEvent : m_resetEvent;
    if (!event.isEmpty())
        emit eventPublished(event);
}

QJsonObject CubePuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("stage"), m_stage);
    state.insert(QStringLiteral("reverse"), m_reverse);
    QJsonArray sequence;
    for (int level : m_sequence)
        sequence.append(level);
    state.insert(QStringLiteral("sequence"), sequence);
    return state;
}

bool CubePuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();

    const int stage = state.value(QStringLiteral("stage")).toInt(Grid);
    if (stage < Grid || stage > Reset) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("魔方机关状态非法。");
        return false;
    }

    QList<int> sequence;
    for (const QJsonValue &value :
         state.value(QStringLiteral("sequence")).toArray()) {
        const int level = value.toInt(-1);
        if (level < 0 || level >= LevelCount) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("魔方机关的按键序列非法。");
            return false;
        }
        sequence.append(level);
    }
    if (sequence.size() > ButtonCount) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("魔方机关的按键序列过长。");
        return false;
    }

    m_stage = stage;
    m_sequence = sequence;
    m_reverse = state.value(QStringLiteral("reverse")).toBool(false);
    return true;
}

QImage initialCubeImage()
{
    return CubeArt::gridImage({});
}

Puzzle *createCubePuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new CubePuzzle(def, sprite);
}
