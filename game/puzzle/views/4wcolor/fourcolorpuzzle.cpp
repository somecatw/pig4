#include "fourcolorpuzzle.h"

#include "4wcolor/fourcolorart.h"
#include "4wcolor/fourcolorview.h"
#include "6wcolor/colorboardart.h"
#include "dynamiccodes.h"

#include <QJsonArray>
#include <QRandomGenerator>

#include <cstdlib>

namespace
{
// 初始 sprite 贴图/兜底用；运行时盘面由 generateRandomBoard() 生成。
QVector<int> defaultBoard()
{
    return {4, 9, 2, 3, 5, 7, 8, 1, 6};
}

// 标准 3×3 幻方：1..9 各出现且仅出现一次，每行/列/斜线和相等（15）。
// 颜色与数字一一对应，所以盘面里的九格不能有重复数字/颜色。
bool isMagicSquareBoard(const QVector<int> &b)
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
// 只保留标准幻方（1..9 各一次），避免线索格出现重复颜色。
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
                    if (isMagicSquareBoard(sq))
                        out.push_back(sq);
                }
            }
        }
        return out;
    }();
    return squares;
}

// 固定格（0,1,4,7,8）是否还能补成一个标准幻方。早期版本可能生成固定
// 格重复、在新规则下无解的盘面。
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
        if (FourColorArt::isEditableCell(i))
            board[i] = 1;
    }
    return board;
}

// 点击一次的换色顺序：1..9 打乱，和“数字 +1”脱钩，避免每次开局都是
// 同一条颜色序列。
QVector<int> shuffledCycle()
{
    QVector<int> cycle{1, 2, 3, 4, 5, 6, 7, 8, 9};
    auto *rng = QRandomGenerator::global();
    for (int i = cycle.size() - 1; i > 0; --i)
        std::swap(cycle[i], cycle[rng->bounded(i + 1)]);
    return cycle;
}
} // namespace

FourColorPuzzle::FourColorPuzzle(const PuzzleDef &def, MeshActor *sprite,
                                 QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_board(generateRandomBoard())
    , m_cycle(shuffledCycle())
    , m_colors(ColorBoardArt::defaultDigitColors())
    , m_codeId(def.config.value("codeId").toString(
          QStringLiteral("6w_color_map")))
    , m_event(def.config.value("event").toString(
          QStringLiteral("puzzle_4wcolor.solved")))
    , m_solvedText(def.config.value("solvedText").toString(
          QStringLiteral("门锁解除。")))
    , m_prompt(def.config.value("prompt").toString(QStringLiteral("交互")))
{
}

QString FourColorPuzzle::debugStateText() const
{
    return m_solved ? QStringLiteral("Solved") : QString();
}

void FourColorPuzzle::bindDynamicCodes(const DynamicCodeRegistry *codes)
{
    if (codes == nullptr)
        return;
    auto sync = [this, codes] {
        const QString mapping = codes->code(m_codeId);
        if (!mapping.isEmpty())
            applyColorMap(mapping);
    };
    sync();
    connect(codes, &DynamicCodeRegistry::codesChanged, this, sync);
}

bool FourColorPuzzle::applyColorMap(const QString &mapping)
{
    const QStringList parts = mapping.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() != ColorBoardArt::DigitCount)
        return false;

    QList<QColor> parsed;
    parsed.reserve(parts.size());
    for (const QString &hex : parts) {
        const QColor color(hex);
        if (!color.isValid())
            return false;
        parsed.push_back(color);
    }

    m_colors = parsed;
    applyWorldAppearance(m_sprite);
    if (m_view != nullptr)
        sendState(m_view);
    return true;
}

void FourColorPuzzle::sendState(PuzzleView *view)
{
    if (view == nullptr)
        return;

    QVariantList board;
    for (int v : m_board)
        board.push_back(v);

    QStringList colors;
    colors.reserve(m_colors.size());
    for (const QColor &color : m_colors)
        colors.push_back(color.name(QColor::HexRgb));

    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(FourColorViewEvents::SetState),
        {{QString::fromLatin1(FourColorViewEvents::Board), board},
         {QString::fromLatin1(FourColorViewEvents::Colors), colors}}
    });
}

bool FourColorPuzzle::isMagicSquare() const
{
    return isMagicSquareBoard(m_board);
}

PuzzleView *FourColorPuzzle::createView(QWidget *parent)
{
    auto *view = new FourColorPuzzleView(parent);
    m_view = view;
    connect(view, &QObject::destroyed, this, [this] { m_view = nullptr; });
    connect(view, &PuzzleView::viewEvent, this,
            [this, view](const PuzzleViewEvent &event) {
        if (m_solved || event.type != QLatin1String(FourColorViewEvents::Increment))
            return;
        const int idx = event.payload.value(
            QString::fromLatin1(FourColorViewEvents::Index)).toInt();
        if (!FourColorArt::isEditableCell(idx) || idx < 0 || idx >= m_board.size())
            return;
        // 按打乱后的顺序换到下一个颜色（不是数字 +1）。
        const int pos = m_cycle.indexOf(m_board.at(idx));
        if (pos < 0)
            m_board[idx] = (m_board[idx] % 9) + 1;
        else
            m_board[idx] = m_cycle.at((pos + 1) % m_cycle.size());
        sendState(view);
        if (isMagicSquare()) {
            m_solved = true;
            emit closeViewRequested();
            if (!m_event.isEmpty())
                emit eventPublished(m_event);
            if (!m_solvedText.isEmpty())
                emit noticeRequested(m_solvedText);
        }
    });
    sendState(view);
    return view;
}

void FourColorPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(FourColorArt::panelImage(m_board, m_colors));
}

QJsonObject FourColorPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("solved"), m_solved);
    QJsonArray arr;
    for (int v : m_board)
        arr.append(v);
    state.insert(QStringLiteral("board"), arr);
    QJsonArray cycle;
    for (int v : m_cycle)
        cycle.append(v);
    state.insert(QStringLiteral("cycle"), cycle);
    return state;
}

bool FourColorPuzzle::restoreState(const QJsonObject &state,
                                   QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    const QJsonArray arr = state.value(QStringLiteral("board")).toArray();
    if (arr.size() != 9) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("4wcolor 幻方盘面大小不是 9。");
        return false;
    }
    QVector<int> restored(9, 1);
    for (int i = 0; i < 9; ++i) {
        const int v = arr.at(i).toInt(-1);
        if (v < 1 || v > 9) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("4wcolor 幻方包含非法数字。");
            return false;
        }
        restored[i] = v;
    }
    m_board = restored;
    m_solved = state.value(QStringLiteral("solved")).toBool(false);

    // 换色顺序：存档里有合法排列就沿用，否则重新打乱（旧存档没有这个字段）。
    m_cycle = shuffledCycle();
    const QJsonArray cycleArr = state.value(QStringLiteral("cycle")).toArray();
    if (cycleArr.size() == 9) {
        QVector<int> cycle;
        bool seen[10] = {};
        bool legal = true;
        for (const QJsonValue &value : cycleArr) {
            const int v = value.toInt(-1);
            if (v < 1 || v > 9 || seen[v]) {
                legal = false;
                break;
            }
            seen[v] = true;
            cycle.push_back(v);
        }
        if (legal)
            m_cycle = cycle;
    }

    // 早期版本可能生成固定格重复、在新规则下无解的盘面；读档时
    // 换成一个新的标准幻方，避免玩家被软锁。
    if (!m_solved && !hasProperCompletion(m_board))
        m_board = generateRandomBoard();

    if (m_view != nullptr)
        sendState(m_view);
    return true;
}

QImage initialFourColorImage()
{
    return FourColorArt::panelImage(defaultBoard(),
                                    ColorBoardArt::defaultDigitColors());
}

Puzzle *createFourColorPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new FourColorPuzzle(def, sprite);
}
