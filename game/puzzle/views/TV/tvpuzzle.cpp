#include "tvpuzzle.h"
#include "tvart.h"
#include "tvcode.h"

#include "worldstate.h"

#include <QDebug>
#include <QRandomGenerator>
#include <QTimer>
#include <algorithm>

namespace {
constexpr int CharacterMs = 500;
constexpr int HiddenRound = 6;
// 原作元件 1056 从第 20 帧放到 40，再跳回第 2 帧走到 20。
// 按 30 fps 和 _1_TV 的 100 ms 轮询折算，轮间约 1.3 秒只显示雪花。
constexpr int PauseMs = 1300;

int frameDuration(int index)
{
    return index == TVArt::tvSequenceCharacters().size() ? PauseMs : CharacterMs;
}
}

TVPuzzle::TVPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : Puzzle(def, sprite, parent)
{
}

QString TVPuzzle::codeId() const
{
    return TVCode::HiddenId;
}

QString TVPuzzle::generateRandomPassword() const
{
    QString code = TVCode::Normal;
    do {
        std::shuffle(code.begin() + TVCode::FixedDigits, code.end(),
                     *QRandomGenerator::global());
    } while (code == TVCode::Normal);
    return code;
}

void TVPuzzle::applyDynamicPassword(const QString &password)
{
    m_hiddenCode = TVCode::isHidden(password) ? password : QString();
    // 读档时动态密码在机关状态之后恢复。
    if (m_on && m_round == HiddenRound)
        refreshWorldFrame();
}

void TVPuzzle::interact(const QString &selectedItemId)
{
    if (m_on)
        return;
    if (selectedItemId != QStringLiteral("remote")
        && selectedItemId != QStringLiteral("remote_with_battery")) {
        emit noticeRequested(QStringLiteral("电视没有反应。也许需要遥控器。"));
        return;
    }
    turnOn();
}

void TVPuzzle::ensureTimers()
{
    if (m_snowTimer == nullptr) {
        m_snowTimer = new QTimer(this);
        m_snowTimer->setInterval(100);
        connect(m_snowTimer, &QTimer::timeout, this, [this] {
            m_seed = m_seed * 1664525u + 1013904223u;
            refreshWorldFrame();
        });
    }
    if (m_charTimer == nullptr) {
        m_charTimer = new QTimer(this);
        m_charTimer->setTimerType(Qt::PreciseTimer);
        connect(m_charTimer, &QTimer::timeout, this, [this] {
            // 末尾多一个无字位置，沿用 charIndex 存档，雪花定时器继续运行。
            const int count = int(TVArt::tvSequenceCharacters().size());
            m_charIndex = m_charIndex < count ? m_charIndex + 1 : 0;
            // 原作首次从 1 开始，超过 6 后归 0，隐藏轮为第 6、13、20…轮。
            if (m_charIndex == 0)
                m_round = (m_round + 1) % (HiddenRound + 1);
            m_charTimer->setInterval(frameDuration(m_charIndex));
            refreshWorldFrame();
        });
    }
}

void TVPuzzle::startPlayback()
{
    if (m_snowTimer != nullptr)
        m_snowTimer->start();
    if (m_charTimer != nullptr)
        m_charTimer->start(frameDuration(m_charIndex));
}

void TVPuzzle::turnOn()
{
    if (m_on)
        return;
    ensureTimers();
    m_on = true;
    m_seed = 0x51a7c3u;
    m_charIndex = 0;
    m_round = 1;
    refreshWorldFrame();
    startPlayback();
    qDebug() << "tv: turned on";
    emit eventPublished(QStringLiteral("tv.on"));
}

void TVPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(TVArt::tvOffImage());
}

void TVPuzzle::refreshWorldState()
{
    if (!m_on) {
        applyWorldAppearance(m_sprite);
        return;
    }
    ensureTimers();
    refreshWorldFrame();
    startPlayback();
}

QJsonObject TVPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("on"), m_on);
    state.insert(QStringLiteral("seed"), double(m_seed));
    state.insert(QStringLiteral("charIndex"), m_charIndex);
    state.insert(QStringLiteral("round"), m_round);
    return state;
}

bool TVPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    m_on = state.value(QStringLiteral("on")).toBool(false);
    m_seed = quint32(state.value(QStringLiteral("seed")).toDouble(0x51a7c3u));
    m_charIndex = state.value(QStringLiteral("charIndex")).toInt(0);
    m_round = state.value(QStringLiteral("round")).toInt(1);
    if (m_round < 0 || m_round > HiddenRound)
        m_round = 1;
    if (m_charIndex < 0 || m_charIndex > TVArt::tvSequenceCharacters().size())
        m_charIndex = 0;
    if (m_snowTimer)
        m_snowTimer->stop();
    if (m_charTimer)
        m_charTimer->stop();
    // 旧档里电视是开的、但没有 tv.on 事实：读档时补齐，保证门槛一致。
    if (m_on && worldState() != nullptr)
        worldState()->setFact(QStringLiteral("event.tv.on"));
    return true;
}

void TVPuzzle::refreshWorldFrame()
{
    const QStringList chars = TVArt::tvSequenceCharacters();
    const QString &positions = m_round == HiddenRound && !m_hiddenCode.isEmpty()
        ? m_hiddenCode : TVCode::Normal;
    QString character;
    int position = 0;
    if (m_charIndex >= 0 && m_charIndex < chars.size()
        && m_charIndex < positions.size()) {
        character = chars.at(m_charIndex);
        position = positions.at(m_charIndex).digitValue();
    }
    setWorldTexture(TVArt::tvCanvasImage(m_seed, character, position));
}

QImage initialTVImage()
{
    return TVArt::tvOffImage();
}

Puzzle *createTVPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new TVPuzzle(def, sprite);
}
