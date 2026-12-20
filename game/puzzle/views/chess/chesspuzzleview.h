#ifndef CHESSPUZZLEVIEW_H
#define CHESSPUZZLEVIEW_H

#include "puzzleui.h"

#include <QVector>

class QKeyEvent;
class ChessBoardCanvas;

// 井字棋 view 的事件表：
//   out: cell { index }
//   in:  setBoard { board: [0|1|2, ...] }
// 0=空，1=玩家 O，2=机关 X。棋盘状态由 ChessPuzzle 持有。
namespace ChessViewEvents
{
inline constexpr auto Cell = "cell";
inline constexpr auto SetBoard = "setBoard";
inline constexpr auto Index = "index";
inline constexpr auto Board = "board";
} // namespace ChessViewEvents

class ChessPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit ChessPuzzleView(QWidget *parent = nullptr);

    void setBoard(const QVector<int> &board);
    QWidget *appearanceWidget() const override;

    // 键盘/自动测试入口：数字 1..9 对应九宫格。
    void activateKey(int number) override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    bool handleContentKey(QKeyEvent *evt) override;

private:
    ChessBoardCanvas *m_boardWidget = nullptr;

    void emitCell(int index);
};

#endif // CHESSPUZZLEVIEW_H
