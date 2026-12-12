#include "rludpuzzle.h"

#include "2w_rlud/rludart.h"
#include "2w_rlud/rludview.h"

#include <QDebug>
#include <QJsonArray>
#include <QRandomGenerator>

#include <random>

namespace
{
// 每段移动写成 (起始格, 步数, 方向)。每个格子只有一条指令；玩家从紫色
// 格出发，按当前格的方向/步数移动，落到哪格就只执行那格的指令，途中
// 经过的格子里的指令仅是干扰项。走到已访问过的格子时形成循环。
// 所有经过的格子的并集就是七段数码管的一位数。
struct TrailMove
{
    int cell;
    int steps;
    char dir;
};
using Trail = QVector<TrailMove>;

// 参考图里能直接读出的 3/8/0 三帧，逐格保留原 token（含干扰项）。
struct FixedFrame
{
    const char *tokens[RludArt::CellCount];
    QVector<int> starts;
};

const FixedFrame *fixedFrame(int digit)
{
    static const FixedFrame three = {
        {"2R", "1R", "4D", "2D", "1R", "1L", "2R", "2R",
         "2L", "1R", "2U", "1R", "2R", "1R", "2L"},
        {0, 6}};
    static const FixedFrame eight = {
        {"2R", "1R", "4D", "2D", "1R", "3D", "2R", "2R",
         "2L", "1D", "2U", "1R", "4U", "1R", "2L"},
        {0, 6}};
    static const FixedFrame zero = {
        {"4D", "1R", "2L", "2D", "1R", "3D", "2R", "2R",
         "1U", "1D", "2U", "1R", "2R", "1R", "4U"},
        {0}};
    if (digit == 3)
        return &three;
    if (digit == 8)
        return &eight;
    if (digit == 0)
        return &zero;
    return nullptr;
}

// 每个数字的预置帧（和原作 m14密码集 的 10 帧对应）。一条 trail 的
// 第一格就是一个紫色起点；3/4/8 需要两条 trail，所以有两个起点。
const QVector<Trail> &trailsForDigit(int digit)
{
    static const QVector<Trail> trails[10] = {
        // 0：外圈
        {{{0, 4, 'D'}, {12, 2, 'R'}, {14, 4, 'U'}, {2, 2, 'L'}}},
        // 1：右列
        {{{2, 4, 'D'}, {14, 4, 'U'}}},
        // 2
        {{{0, 2, 'R'}, {2, 2, 'D'}, {8, 2, 'L'}, {6, 2, 'D'},
          {12, 2, 'R'}, {14, 2, 'L'}}},
        // 3：上/右/下 + 中横
        {{{0, 2, 'R'}, {2, 4, 'D'}, {14, 2, 'L'}, {12, 2, 'R'}},
         {{6, 2, 'R'}, {8, 2, 'L'}}},
        // 4：左上/中横/右下 + 右上
        {{{0, 2, 'D'}, {6, 2, 'R'}, {8, 2, 'D'}, {14, 2, 'U'}},
         {{2, 2, 'D'}}},
        // 5
        {{{2, 2, 'L'}, {0, 2, 'D'}, {6, 2, 'R'}, {8, 2, 'D'},
          {14, 2, 'L'}, {12, 2, 'R'}}},
        // 6
        {{{2, 2, 'L'}, {0, 2, 'D'}, {6, 2, 'R'}, {8, 2, 'D'},
          {14, 2, 'L'}, {12, 2, 'U'}}},
        // 7
        {{{0, 2, 'R'}, {2, 4, 'D'}, {14, 4, 'U'}}},
        // 8：外圈 + 中横
        {{{0, 2, 'R'}, {2, 4, 'D'}, {14, 2, 'L'}, {12, 4, 'U'}},
         {{6, 2, 'R'}, {8, 2, 'L'}}},
        // 9
        {{{12, 2, 'R'}, {14, 4, 'U'}, {2, 2, 'L'}, {0, 2, 'D'},
          {6, 2, 'R'}, {8, 2, 'U'}}},
    };
    return trails[qBound(0, digit, 9)];
}

QString decoyToken(std::mt19937 &rng, int cell)
{
    static const char dirs[4] = {'R', 'L', 'U', 'D'};
    const int r = cell / RludArt::GroupColumns;
    const int c = cell % RludArt::GroupColumns;
    for (int tries = 0; tries < 32; ++tries) {
        const int steps = 1 + int(rng() % 4u);
        const char dir = dirs[rng() % 4u];
        int dr = 0;
        int dc = 0;
        if (dir == 'R') dc = 1;
        else if (dir == 'L') dc = -1;
        else if (dir == 'U') dr = -1;
        else dr = 1;
        const int nr = r + dr * steps;
        const int nc = c + dc * steps;
        if (nr >= 0 && nr < RludArt::Rows
            && nc >= 0 && nc < RludArt::GroupColumns) {
            return QString::number(steps) + QLatin1Char(dir);
        }
    }
    // 32 次都没撞上合法方向时给一个一定在界内的单步干扰。
    return cell % RludArt::GroupColumns + 1 < RludArt::GroupColumns
        ? QStringLiteral("1R") : QStringLiteral("1L");
}

RludArt::Group buildGroup(int digit)
{
    RludArt::Group group;
    group.moves.resize(RludArt::CellCount);

    if (const FixedFrame *fixed = fixedFrame(digit)) {
        for (int cell = 0; cell < RludArt::CellCount; ++cell)
            group.moves[cell] = QString::fromLatin1(fixed->tokens[cell]);
        group.starts = fixed->starts;
        return group;
    }

    // 同一个数字的帧固定（原作就是 10 个预置帧），随机密码只负责选帧。
    std::mt19937 rng(0x9e3779b9u * quint32(qBound(0, digit, 9) + 1)
                     + 0x51ed270bu);

    const QVector<Trail> &trails = trailsForDigit(digit);
    QVector<bool> executed(RludArt::CellCount, false);
    for (const Trail &trail : trails) {
        for (const TrailMove &move : trail) {
            if (move.cell < 0 || move.cell >= RludArt::CellCount)
                continue;
            executed[move.cell] = true;
            group.moves[move.cell] = QString::number(move.steps)
                + QLatin1Char(move.dir);
        }
        if (!trail.isEmpty()) {
            const int start = trail.first().cell;
            if (!group.starts.contains(start))
                group.starts.push_back(start);
        }
    }

    for (int cell = 0; cell < RludArt::CellCount; ++cell) {
        if (!executed.at(cell))
            group.moves[cell] = decoyToken(rng, cell);
    }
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
