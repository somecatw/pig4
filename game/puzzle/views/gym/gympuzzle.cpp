#include "gympuzzle.h"
#include "gymart.h"
#include "gymview.h"

#include <QJsonArray>
#include <QRandomGenerator>

#include <cstdlib>

namespace
{
QVector<int> defaultBoard()
{
    return {4, 3, 1, 1, 5, 1, 1, 7, 6};
}

// 标准 3×3 幻方：1..9 各出现且仅出现一次，每行/列/斜线和相等（15）。
bool isProperMagicSquare(const QVector<int> &b)
{
    if (b.size() != 9)
        return false;

    bool seen[10] = {};
    for (int v : b) {
        if (v < 1 || v > 9 || seen[v])
            return false;
        seen[v] = true;
    }

    constexpr int target = 15;
    return (b[0] + b[1] + b[2] == target)
        && (b[3] + b[4] + b[5] == target)
        && (b[6] + b[7] + b[8] == target)
        && (b[0] + b[3] + b[6] == target)
        && (b[1] + b[4] + b[7] == target)
        && (b[2] + b[5] + b[8] == target)
        && (b[0] + b[4] + b[8] == target)
        && (b[2] + b[4] + b[6] == target);
}

// 3×3 幻方通解：
// [c+a,   c-a-b, c+b  ]
// [c-a+b, c,     c+a-b]
// [c-b,   c+a+b, c-a  ]
// 只保留标准幻方（1..9 各一次），避免线索格出现重复数字。
const QVector<QVector<int>> &properMagicSquares()
{
    static const QVector<QVector<int>> squares = [] {
        QVector<QVector<int>> out;
        for (int c = 2; c <= 8; ++c) {
            for (int a = -4; a <= 4; ++a) {
                if (a == 0)
                    continue;
                for (int b = -4; b <= 4; ++b) {
                    if (b == 0 || std::abs(a) == std::abs(b))
                        continue;
                    const QVector<int> sq = {
                        c + a,     c - a - b, c + b,
                        c - a + b, c,         c + a - b,
                        c - b,     c + a + b, c - a
                    };
                    if (isProperMagicSquare(sq))
                        out.push_back(sq);
                }
            }
        }
        return out;
    }();
    return squares;
}

// 固定格（0,1,4,7,8）是否还能补成一个标准幻方。旧存档的宽松生成可能
// 留下固定格重复、在新规则下无解的盘面。
bool hasProperCompletion(const QVector<int> &board)
{
    static constexpr int fixedCells[] = {0, 1, 4, 7, 8};
    for (const QVector<int> &square : properMagicSquares()) {
        bool matches = true;
        for (int index : fixedCells) {
            if (board.at(index) != square.at(index)) {
                matches = false;
                break;
            }
        }
        if (matches)
            return true;
    }
    return false;
}

// 随机挑一个标准幻方，固定 5 个已知格，4 个可编辑格初始化为 1。
QVector<int> generateRandomBoard()
{
    const auto &candidates = properMagicSquares();
    if (candidates.isEmpty())
        return defaultBoard();

    auto *rng = QRandomGenerator::global();
    QVector<int> board = candidates.at(rng->bounded(candidates.size()));
    for (int i = 0; i < 9; ++i) {
        if (GymArt::isEditableCell(i))
            board[i] = 1;
    }
    return board;
}
} // namespace

GymPuzzle::GymPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_board(generateRandomBoard())
    , m_event(def.config.value("event").toString(QStringLiteral("puzzle_gym.solved")))
    , m_solvedText(def.config.value("solvedText").toString(QStringLiteral("门锁解除。")))
    , m_prompt(def.config.value("prompt").toString(QStringLiteral("交互")))
{
}

QString GymPuzzle::debugStateText() const
{
    return m_solved ? QStringLiteral("Solved") : QString();
}

void GymPuzzle::sendBoard(PuzzleView *view)
{
    if (view == nullptr)
        return;
    QVariantList list;
    for (int v : m_board)
        list.push_back(v);
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(GymViewEvents::SetBoard),
        {{QString::fromLatin1(GymViewEvents::Board), list}}
    });
}

bool GymPuzzle::isMagicSquare() const
{
    return isProperMagicSquare(m_board);
}

PuzzleView *GymPuzzle::createView(QWidget *parent)
{
    auto *view = new GymPuzzleView(parent);
    connect(view, &PuzzleView::viewEvent, this, [this, view](const PuzzleViewEvent &event) {
        if (m_solved || event.type != QLatin1String(GymViewEvents::Increment))
            return;
        const int idx = event.payload.value(
            QString::fromLatin1(GymViewEvents::Index)).toInt();
        if (!GymArt::isEditableCell(idx) || idx < 0 || idx >= m_board.size())
            return;
        m_board[idx] = (m_board[idx] % 9) + 1;
        sendBoard(view);
        if (isMagicSquare()) {
            m_solved = true;
            emit closeViewRequested();
            if (!m_event.isEmpty())
                emit eventPublished(m_event);
            if (!m_solvedText.isEmpty())
                emit noticeRequested(m_solvedText);
        }
    });
    sendBoard(view);
    return view;
}

void GymPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(GymArt::panelImage(m_board));
}

QJsonObject GymPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("solved"), m_solved);
    QJsonArray arr;
    for (int v : m_board)
        arr.append(v);
    state.insert(QStringLiteral("board"), arr);
    return state;
}

bool GymPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    const QJsonArray arr = state.value(QStringLiteral("board")).toArray();
    if (arr.size() != 9) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("健身室幻方盘面大小不是 9。");
        return false;
    }
    QVector<int> restored(9, 1);
    for (int i = 0; i < 9; ++i) {
        const int v = arr.at(i).toInt(-1);
        if (v < 1 || v > 9) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("健身室幻方包含非法数字。");
            return false;
        }
        restored[i] = v;
    }
    m_board = restored;
    m_solved = state.value(QStringLiteral("solved")).toBool(false);

    // 旧存档可能来自宽松生成：固定格重复的盘面在新规则下无解，
    // 读档时换成一个新的标准幻方，避免玩家被软锁。
    if (!m_solved && !hasProperCompletion(m_board))
        m_board = generateRandomBoard();
    return true;
}

QImage initialGymImage()
{
    return GymArt::panelImage(defaultBoard());
}

Puzzle *createGymPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new GymPuzzle(def, sprite);
}
