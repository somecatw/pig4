#include "moonpuzzle.h"

#include "dynamiccodes.h"
#include "moonart.h"
#include "moonview.h"
#include "worldstate.h"

#include <QJsonArray>
#include <QRandomGenerator>

namespace
{
bool isDigits(const QString &text)
{
    for (QChar ch : text) {
        if (!ch.isDigit())
            return false;
    }
    return !text.isEmpty();
}
} // namespace

MoonPuzzle::MoonPuzzle(const PuzzleDef &def, MeshActor *sprite,
                       QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_moonItem(def.config.value(QStringLiteral("item")).toString(
          QStringLiteral("moon_block")))
    , m_reward(def.config.value(QStringLiteral("reward")).toString(
          QStringLiteral("key_5")))
    , m_code5Id(def.config.value(QStringLiteral("codeId")).toString(
          QStringLiteral("pc_code")))
    , m_rludCodeId(def.config.value(QStringLiteral("codeId4")).toString(
          QStringLiteral("2w_rlud_code")))
    , m_event(def.config.value(QStringLiteral("event")).toString(
          QStringLiteral("puzzle_4wmoon.solved")))
    , m_prompt(def.config.value(QStringLiteral("prompt")).toString(
          QStringLiteral("查看")))
{
    // 正常情况密码由二楼 RLUD 的四位密码推导；只有缺少那个机关时
    // 才退回 building.json 里写的固定密码。
    const QString fallback =
        def.config.value(QStringLiteral("solution")).toString();
    if (fallback.size() == MoonArt::DigitCount && isDigits(fallback))
        m_solution = fallback;
}

QString MoonPuzzle::debugStateText() const
{
    if (!m_solved)
        return m_moonInserted ? QStringLiteral("Moon inserted") : QString();
    return m_keyTaken ? QStringLiteral("Solved, key taken")
                      : QStringLiteral("Solved");
}

QString MoonPuzzle::generateRandomPassword() const
{
    QString out;
    out.reserve(MoonArt::Code5Count);
    for (int i = 0; i < MoonArt::Code5Count; ++i) {
        out.append(QChar(QLatin1Char('0').unicode()
                         + QRandomGenerator::global()->bounded(10)));
    }
    return out;
}

void MoonPuzzle::applyDynamicPassword(const QString &password)
{
    if (password.size() != MoonArt::Code5Count || !isDigits(password))
        return;
    m_code5 = password;
    applyWorldAppearance(m_sprite);
}

void MoonPuzzle::applyRludCode(const QString &rludCode)
{
    if (rludCode.size() != 4 || !isDigits(rludCode))
        return;
    const QString solution = QStringLiteral("0") + rludCode
        + QStringLiteral("0");
    if (solution == m_solution)
        return;
    m_solution = solution;
    applyWorldAppearance(m_sprite);
}

void MoonPuzzle::bindDynamicCodes(const DynamicCodeRegistry *codes)
{
    if (codes == nullptr)
        return;

    const auto sync = [this, codes] {
        const QString code5 = codes->code(m_code5Id);
        if (!code5.isEmpty() && code5 != m_code5)
            applyDynamicPassword(code5);
        applyRludCode(codes->code(m_rludCodeId));
    };
    sync();
    connect(codes, &DynamicCodeRegistry::codesChanged, this, sync);
}

QString MoonPuzzle::digitsString() const
{
    QString out;
    out.reserve(m_digits.size());
    for (int digit : m_digits)
        out.append(QChar(QLatin1Char('0').unicode() + digit));
    return out;
}

void MoonPuzzle::sendState(PuzzleView *view)
{
    if (view == nullptr)
        return;

    QVariantList digits;
    for (int digit : m_digits)
        digits.push_back(digit);

    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(MoonViewEvents::SetState),
        {{QString::fromLatin1(MoonViewEvents::MoonInserted), m_moonInserted},
         {QString::fromLatin1(MoonViewEvents::Solved), m_solved},
         {QString::fromLatin1(MoonViewEvents::KeyTaken), m_keyTaken},
         {MoonViewEvents::SecondOpen, m_secondOpen},
         {MoonViewEvents::BatteryTaken, m_batteryTaken},
         {QString::fromLatin1(MoonViewEvents::Digits), digits},
         {QString::fromLatin1(MoonViewEvents::Code5), m_code5},
         {QString::fromLatin1(MoonViewEvents::MoonItem), m_moonItem}}
    });
}

PuzzleView *MoonPuzzle::createView(QWidget *parent)
{
    auto *view = new MoonPuzzleView(parent);

    connect(view, &PuzzleView::viewEvent, this,
            [this, view](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(MoonViewEvents::Place)) {
            if (m_moonInserted || m_solved)
                return;
            const QString id = event.payload.value(
                QString::fromLatin1(MoonViewEvents::ItemId)).toString();
            if (id != m_moonItem)
                return;
            m_moonInserted = true;
            emit itemConsumed(id);
            sendState(view);
            return;
        }

        if (event.type == QLatin1String(MoonViewEvents::Increment)) {
            // 板子没露出来之前数字格点不动。
            if (!m_moonInserted || m_secondOpen)
                return;
            const int index = event.payload.value(
                QString::fromLatin1(MoonViewEvents::Index)).toInt();
            if (index < 0 || index >= m_digits.size())
                return;
            m_digits[index] = (m_digits.at(index) + 1) % 10;
            if (!m_solved && digitsString() == m_solution && worldState()
                && worldState()->hasFact("event.puzzle_2w_rlud.solved")) {
                m_solved = true;
                if (!m_event.isEmpty())
                    emit eventPublished(m_event);
            } else if (m_solved && digitsString() == "000048" && worldState()
                       && worldState()->hasFact("event.puzzle_computer.solved")) {
                m_secondOpen = true;
                emit eventPublished("puzzle_4wmoon.opened");
            }
            sendState(view);
            return;
        }

        if (event.type == MoonViewEvents::TakeBattery && m_secondOpen && !m_batteryTaken) {
            m_batteryTaken = true;
            emit itemGranted("battery_2");
            sendState(view);
            return;
        }
        if (event.type == QLatin1String(MoonViewEvents::TakeKey)) {
            if (!m_solved || m_keyTaken)
                return;
            m_keyTaken = true;
            emit itemGranted(m_reward);
            sendState(view);
            return;
        }
    });

    sendState(view);
    return view;
}

void MoonPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;

    MoonArt::State state;
    state.moonInserted = m_moonInserted;
    state.solved = m_solved;
    state.keyTaken = m_keyTaken;
    state.secondOpen = m_secondOpen;
    state.batteryTaken = m_batteryTaken;
    state.digits = m_digits;
    state.code5 = m_code5;
    state.coverSlide = m_moonInserted ? 1.0 : 0.0;
    state.boardSlide = state.boardTarget();
    setWorldTexture(MoonArt::panelImage(state));
}

QJsonObject MoonPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("moonInserted"), m_moonInserted);
    state.insert(QStringLiteral("solved"), m_solved);
    state.insert(QStringLiteral("keyTaken"), m_keyTaken);
    state.insert("secondOpen", m_secondOpen);
    state.insert("batteryTaken", m_batteryTaken);
    QJsonArray digits;
    for (int digit : m_digits)
        digits.append(digit);
    state.insert(QStringLiteral("digits"), digits);
    if (!m_solution.isEmpty())
        state.insert(QStringLiteral("solution"), m_solution);
    if (!m_code5.isEmpty())
        state.insert(QStringLiteral("code5"), m_code5);
    return state;
}

bool MoonPuzzle::restoreState(const QJsonObject &state,
                              QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();

    const QJsonArray digits = state.value(QStringLiteral("digits")).toArray();
    if (digits.size() != MoonArt::DigitCount) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("月形凹槽的数字位数不是 6。");
        return false;
    }
    QVector<int> restored(MoonArt::DigitCount, 0);
    for (int i = 0; i < restored.size(); ++i) {
        const int value = digits.at(i).toInt(-1);
        if (value < 0 || value > 9) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("月形凹槽包含非法数字。");
            return false;
        }
        restored[i] = value;
    }

    m_digits = restored;
    m_moonInserted = state.value(QStringLiteral("moonInserted")).toBool(false);
    m_solved = state.value(QStringLiteral("solved")).toBool(false);
    m_keyTaken = state.value(QStringLiteral("keyTaken")).toBool(false);
    m_secondOpen = m_solved && state.value("secondOpen").toBool();
    m_batteryTaken = m_secondOpen && state.value("batteryTaken").toBool();

    const QString solution = state.value(QStringLiteral("solution")).toString();
    if (solution.size() == MoonArt::DigitCount && isDigits(solution))
        m_solution = solution;

    const QString code5 = state.value(QStringLiteral("code5")).toString();
    if (code5.size() == MoonArt::Code5Count && isDigits(code5))
        m_code5 = code5;

    return true;
}

QImage initialMoonImage()
{
    return MoonArt::initialImage();
}

Puzzle *createMoonPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new MoonPuzzle(def, sprite);
}
