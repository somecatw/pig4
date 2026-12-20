#include "rludpuzzle.h"

#include "2w_rlud/rludart.h"
#include "2w_rlud/rludview.h"

#include <QDebug>
#include <QJsonArray>
#include <QRandomGenerator>

namespace
{
// FLA 元件 992 的前十帧。_14_Move.showMiti 用密码位 + 1 选帧。
// 青色干扰项也是固定的。起点按行优先编号，对应原图中的紫色字形。
struct FixedFrame
{
    const char *tokens[RludArt::CellCount];
    QVector<int> starts;
};

RludArt::Group buildGroup(int digit)
{
    static const FixedFrame frames[] = {
        // 0
        {{"4D", "1R", "2L", "2D", "1R", "3D", "2R", "2R", "1U", "1D", "2U", "1R", "2R", "1R", "4U"}, {0}},
        // 1
        {{"4D", "1R", "2L", "2R", "1R", "3D", "2D", "2R", "1U", "1L", "2U", "1R", "2U", "1R", "2L"}, {0}},
        // 2
        {{"2R", "1R", "2D", "2D", "1R", "1L", "2D", "2R", "2L", "1R", "2U", "1R", "2R", "1R", "2L"}, {0}},
        // 3
        {{"2R", "1R", "4D", "2D", "1R", "1L", "2R", "2R", "2L", "1R", "2U", "1R", "2R", "1R", "2L"}, {0, 6}},
        // 4
        {{"2D", "1R", "4D", "2D", "1R", "1L", "2U", "2R", "2L", "1R", "2U", "1R", "2R", "1R", "2U"}, {2}},
        // 5
        {{"2D", "1R", "2L", "3D", "1R", "1L", "2R", "2R", "2D", "1R", "2U", "1R", "2R", "1R", "2L"}, {2}},
        // 6
        {{"2D", "1R", "2L", "3D", "1R", "1L", "2R", "2R", "2D", "1R", "2U", "1R", "3U", "1R", "2L"}, {2}},
        // 7
        {{"2R", "1R", "4D", "2D", "1R", "1L", "2R", "2R", "2D", "1D", "2U", "1R", "1U", "1R", "2U"}, {0}},
        // 8
        {{"2R", "1R", "4D", "2D", "1R", "3D", "2R", "2R", "2L", "1D", "2U", "1R", "4U", "1R", "2L"}, {0, 6}},
        // 9
        {{"2D", "1R", "2L", "2D", "1R", "3D", "2R", "2R", "1U", "1D", "2U", "1R", "2R", "1R", "2L"}, {2}},
    };
    const auto &frame = frames[digit];
    RludArt::Group group;
    group.starts = frame.starts;
    for (const auto *token : frame.tokens)
        group.moves.append(QString::fromLatin1(token));
    return group;
}

RludArt::Groups buildGroups(const QString &password)
{
    RludArt::Groups groups;
    if (password.size() != RludArt::DigitCount)
        return groups;
    for (int i = 0; i < RludArt::DigitCount; ++i) {
        const int digit = password.at(i).digitValue();
        groups.push_back(buildGroup(qBound(0, digit, 9)));
    }
    return groups;
}
} // namespace

RludPuzzle::RludPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_password(QStringLiteral("0000"))
    , m_codeId(def.config.value("codeId").toString(
          QStringLiteral("2w_rlud_code")))
    , m_event(def.config.value("event").toString(
          QStringLiteral("puzzle_2w_rlud.solved")))
{
    m_groups = buildGroups(m_password);
}

QString RludPuzzle::debugStateText() const
{
    if (!m_solved)
        return {};
    return m_batteryTaken ? QStringLiteral("Solved, battery taken")
                          : QStringLiteral("Solved");
}

QString RludPuzzle::generateRandomPassword() const
{
    QString out;
    out.reserve(RludArt::DigitCount);
    for (int i = 0; i < RludArt::DigitCount; ++i)
        out.append(QChar(QLatin1Char('0').unicode()
                         + QRandomGenerator::global()->bounded(10)));
    return out;
}

void RludPuzzle::applyDynamicPassword(const QString &password)
{
    if (password.size() != RludArt::DigitCount)
        return;
    for (QChar ch : password) {
        if (!ch.isDigit())
            return;
    }
    m_password = password;
    m_groups = buildGroups(password);
    applyWorldAppearance(m_sprite);
}

QString RludPuzzle::digitsString() const
{
    QString out;
    for (int d : m_digits)
        out.append(QChar(QLatin1Char('0').unicode() + d));
    return out;
}

void RludPuzzle::sendState(PuzzleView *view)
{
    if (view == nullptr)
        return;
    QVariantList digits;
    for (int d : m_digits)
        digits.push_back(d);

    QVariantList groupList;
    for (const RludArt::Group &group : m_groups) {
        QVariantList moves;
        for (const QString &move : group.moves)
            moves.push_back(move);
        QVariantMap map;
        map.insert(QStringLiteral("moves"), moves);
        QVariantList starts;
        for (int start : group.starts)
            starts.push_back(start);
        map.insert(QStringLiteral("starts"), starts);
        groupList.push_back(map);
    }

    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(RludViewEvents::SetState),
        {{QString::fromLatin1(RludViewEvents::Digits), digits},
         {QString::fromLatin1(RludViewEvents::Groups), groupList},
         {QString::fromLatin1(RludViewEvents::Solved), m_solved},
         {QString::fromLatin1(RludViewEvents::BatteryTaken), m_batteryTaken}}
    });
}

PuzzleView *RludPuzzle::createView(QWidget *parent)
{
    auto *view = new RludPuzzleView(parent);
    connect(view, &PuzzleView::viewEvent, this,
            [this, view](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(RludViewEvents::Increment)) {
            if (m_solved)
                return;
            const int index = event.payload.value(
                QString::fromLatin1(RludViewEvents::Index)).toInt();
            if (index < 0 || index >= m_digits.size())
                return;
            m_digits[index] = (m_digits[index] + 1) % 10;
            if (digitsString() == m_password) {
                m_solved = true;
                applyWorldAppearance(m_sprite);
                if (!m_event.isEmpty())
                    emit eventPublished(m_event);
            }
            sendState(view);
            return;
        }

        if (event.type == QLatin1String(RludViewEvents::TakeBattery)) {
            if (!m_solved || m_batteryTaken)
                return;
            m_batteryTaken = true;
            applyWorldAppearance(m_sprite);
            emit itemGranted(QStringLiteral("battery"));
            sendState(view);
            qDebug() << "2w_rlud: battery taken";
        }
    });

    sendState(view);
    return view;
}

void RludPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(RludArt::panelImage(m_digits, m_groups,
                                        m_solved ? 1.0 : 0.0,
                                        m_solved, m_batteryTaken));
}

QJsonObject RludPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("solved"), m_solved);
    state.insert(QStringLiteral("batteryTaken"), m_batteryTaken);
    QJsonArray digits;
    for (int d : m_digits)
        digits.append(d);
    state.insert(QStringLiteral("digits"), digits);
    return state;
}

bool RludPuzzle::restoreState(const QJsonObject &state,
                              QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();

    const QJsonArray digits = state.value(QStringLiteral("digits")).toArray();
    if (digits.size() != RludArt::DigitCount) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("RLUD 数字轮数量不是 4。");
        return false;
    }
    QVector<int> restored(RludArt::DigitCount, 0);
    for (int i = 0; i < restored.size(); ++i) {
        const int v = digits.at(i).toInt(-1);
        if (v < 0 || v > 9) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("RLUD 数字轮包含非法数字。");
            return false;
        }
        restored[i] = v;
    }
    m_digits = restored;
    m_solved = state.value(QStringLiteral("solved")).toBool(false);
    m_batteryTaken = state.value(QStringLiteral("batteryTaken")).toBool(false);
    return true;
}

QImage initialRludImage()
{
    return RludArt::panelImage(QVector<int>{0, 0, 0, 0},
                               buildGroups(QStringLiteral("0000")),
                               0.0, false, false);
}

Puzzle *createRludPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new RludPuzzle(def, sprite);
}
