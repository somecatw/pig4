#include "chesspuzzle.h"
#include "chessart.h"
#include "chesspuzzleview.h"

#include <QJsonArray>
#include <QRandomGenerator>
#include <QTimer>

namespace {

bool chessLine(const QVector<int> &board, int mark)
{
    static const int lines[8][3] = {
        {0, 1, 2}, {3, 4, 5}, {6, 7, 8},
        {0, 3, 6}, {1, 4, 7}, {2, 5, 8},
        {0, 4, 8}, {2, 4, 6},
    };
    for (const auto &line : lines) {
        if (board.value(line[0]) == mark
            && board.value(line[1]) == mark
            && board.value(line[2]) == mark) {
            return true;
        }
    }
    return false;
}

} // namespace

ChessPuzzle::ChessPuzzle(const PuzzleDef &def, MeshActor *sprite,
                         QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_event(def.config.value("event").toString(
          QStringLiteral("puzzle_1E.solved")))
    , m_solvedText(def.config.value("solvedText").toString(
          QStringLiteral("三子连线，机关解除")))
    , m_prompt(def.config.value("prompt").toString(QStringLiteral("下棋")))
{
}

QString ChessPuzzle::debugStateText() const
{
    return m_solved ? QStringLiteral("Solved") : QString();
}

void ChessPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(chessBoardImage(m_board));
}

QJsonObject ChessPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("solved"), m_solved);
    QJsonArray board;
    for (int mark : m_board)
        board.append(mark);
    state.insert(QStringLiteral("board"), board);
    state.insert(QStringLiteral("playerTurn"), m_playerTurn);
    return state;
}

bool ChessPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    const QJsonArray board = state.value(QStringLiteral("board")).toArray();
    if (board.size() != 9) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("井字棋盘面大小不是 9。");
        return false;
    }
    QVector<int> restored(9, Empty);
    for (int i = 0; i < 9; ++i) {
        const int mark = board.at(i).toInt(-1);
        if (mark < Empty || mark > Ai) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("井字棋盘面有非法棋子。");
            return false;
        }
        restored[i] = mark;
    }
    m_board = restored;
    m_playerTurn = state.value(QStringLiteral("playerTurn")).toBool(true);
    m_aiPending = false;
    m_solved = state.value(QStringLiteral("solved")).toBool(false);
    if (m_view != nullptr)
        refreshBoard();
    return true;
}

PuzzleView *ChessPuzzle::createView(QWidget *parent)
{
    auto *view = new ChessPuzzleView(parent);
    m_view = view;

    connect(view, &PuzzleView::viewEvent, this,
            [this](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(ChessViewEvents::Cell)) {
            bool ok = false;
            const int index = event.payload.value(
                QString::fromLatin1(ChessViewEvents::Index)).toInt(&ok);
            if (ok)
                handlePlayerMove(index);
        }
    });
    connect(view, &QObject::destroyed, this, [this, view] {
        if (m_view == view)
            m_view = nullptr;
    });

    refreshBoard();
    bool boardEmpty = true;
    for (int mark : m_board) {
        if (mark != Empty) {
            boardEmpty = false;
            break;
        }
    }
    showFeedback(m_playerTurn
                     ? (boardEmpty ? QStringLiteral("你执 X，先手")
                                   : QStringLiteral("继续，轮到你落子"))
                     : QStringLiteral("机关正在落子……"),
                 1600);
    return view;
}

bool ChessPuzzle::hasWinner(int mark) const
{
    return chessLine(m_board, mark);
}

bool ChessPuzzle::isFull() const
{
    for (int cell : m_board) {
        if (cell == Empty)
            return false;
    }
    return true;
}

int ChessPuzzle::findWinningMove(int mark) const
{
    QVector<int> board = m_board;
    for (int i = 0; i < board.size(); ++i) {
        if (board.at(i) != Empty)
            continue;
        board[i] = mark;
        const bool win = chessLine(board, mark);
        board[i] = Empty;
        if (win)
            return i;
    }
    return -1;
}

int ChessPuzzle::chooseAiMove() const
{
    int move = findWinningMove(Ai);
    if (move >= 0)
        return move;
    move = findWinningMove(Player);
    if (move >= 0)
        return move;

    QVector<int> candidates;
    for (int i = 0; i < m_board.size(); ++i) {
        if (m_board.at(i) == Empty && i != 4)
            candidates.push_back(i);
    }
    if (candidates.isEmpty()) {
        for (int i = 0; i < m_board.size(); ++i) {
            if (m_board.at(i) == Empty)
                candidates.push_back(i);
        }
    }
    if (candidates.isEmpty())
        return -1;
    const int pick = QRandomGenerator::global()->bounded(int(candidates.size()));
    return candidates.at(pick);
}

void ChessPuzzle::handlePlayerMove(int index)
{
    if (m_solved || !m_playerTurn || m_aiPending)
        return;
    if (index < 0 || index >= m_board.size() || m_board.at(index) != Empty)
        return;

    m_board[index] = Player;
    m_playerTurn = false;
    refreshBoard();

    if (hasWinner(Player)) {
        m_solved = true;
        emit closeViewRequested();
        if (!m_event.isEmpty())
            emit eventPublished(m_event);
        if (!m_solvedText.isEmpty())
            emit noticeRequested(m_solvedText);
        return;
    }
    if (isFull()) {
        showFeedback(QStringLiteral("平局，重新开始。"), 900);
        QTimer::singleShot(900, this, [this] {
            if (!m_solved)
                resetRound();
        });
        return;
    }

    m_aiPending = true;
    QTimer::singleShot(280, this, [this] {
        performAiMove();
    });
}

void ChessPuzzle::performAiMove()
{
    m_aiPending = false;
    if (m_solved || m_playerTurn)
        return;

    const int move = chooseAiMove();
    if (move < 0) {
        resetRound();
        return;
    }

    m_board[move] = Ai;
    refreshBoard();

    if (hasWinner(Ai)) {
        showFeedback(QStringLiteral("你输了……"), 900);
        QTimer::singleShot(900, this, [this] {
            if (!m_solved)
                resetRound();
        });
        return;
    }
    if (isFull()) {
        showFeedback(QStringLiteral("平局，重新开始。"), 900);
        QTimer::singleShot(900, this, [this] {
            if (!m_solved)
                resetRound();
        });
        return;
    }

    m_playerTurn = true;
}

void ChessPuzzle::resetRound()
{
    if (m_solved)
        return;
    m_board.fill(Empty);
    m_playerTurn = true;
    m_aiPending = false;
    refreshBoard();
    showFeedback(QStringLiteral("你执 X，先手"), 1400);
}

void ChessPuzzle::refreshBoard()
{
    if (m_view != nullptr) {
        QVariantList values;
        values.reserve(m_board.size());
        for (int mark : m_board)
            values.push_back(mark);
        m_view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(ChessViewEvents::SetBoard),
            {{QString::fromLatin1(ChessViewEvents::Board), values}}
        });
    }
    setWorldTexture(chessBoardImage(m_board));
}

void ChessPuzzle::showFeedback(const QString &text, int durationMs)
{
    if (m_view == nullptr)
        return;
    m_view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(ChessViewEvents::Feedback),
        {{QString::fromLatin1(ChessViewEvents::Text), text},
         {QString::fromLatin1(ChessViewEvents::DurationMs), durationMs}}
    });
}

QImage initialChessImage()
{
    return chessBoardImage(QVector<int>(9, 0));
}

Puzzle *createChessPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new ChessPuzzle(def, sprite);
}
