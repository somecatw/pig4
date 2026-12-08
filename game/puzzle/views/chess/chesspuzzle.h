#ifndef CHESSPUZZLE_H
#define CHESSPUZZLE_H

#include "puzzle.h"
#include <QVector>

class ChessPuzzleView;

// 一楼东走廊的井字棋机关：玩家先手执 X，机关执 O。
// 机关优先自己连成三子，其次堵玩家，否则从非中心空格随机落子。
class ChessPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit ChessPuzzle(const PuzzleDef &def, MeshActor *sprite,
                         QObject *parent = nullptr);

    bool targetable() const override { return !m_solved; }
    QString promptText(const QString &) const override { return m_prompt; }
    QString debugStateText() const override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    enum Mark { Empty = 0, Player = 1, Ai = 2 };

    QVector<int> m_board = QVector<int>(9, Empty);
    bool m_playerTurn = true;
    bool m_aiPending = false;
    bool m_solved = false;
    QString m_event;
    QString m_solvedText;
    QString m_prompt;
    ChessPuzzleView *m_view = nullptr;

    void handlePlayerMove(int index);
    void performAiMove();
    void resetRound();
    void refreshBoard();
    void showFeedback(const QString &text, int durationMs = 1200);
    int findWinningMove(int mark) const;
    int chooseAiMove() const;
    bool hasWinner(int mark) const;
    bool isFull() const;
};

QImage initialChessImage();
Puzzle *createChessPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // CHESSPUZZLE_H
