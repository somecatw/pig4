#ifndef CHESSPUZZLEVIEW_H
#define CHESSPUZZLEVIEW_H

#include "puzzleui.h"

#include <QVector>

class QKeyEvent;
class QLabel;
class QTimer;
class ChessBoardCanvas;

// 井字棋 view 的事件表：
//   out: cell { index }
//   in:  setBoard { board: [0|1|2, ...] }, feedback { text, durationMs }
// 0=空，1=玩家 X，2=机关 O。棋盘状态由 ChessPuzzle 持有。
namespace ChessViewEvents
{
inline constexpr auto Cell = "cell";
inline constexpr auto SetBoard = "setBoard";
inline constexpr auto Feedback = "feedback";
inline constexpr auto Index = "index";
inline constexpr auto Board = "board";
inline constexpr auto Text = "text";
inline constexpr auto DurationMs = "durationMs";
} // namespace ChessViewEvents

class ChessPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit ChessPuzzleView(QWidget *parent = nullptr);

    void setBoard(const QVector<int> &board);
    void setFeedback(const QString &text, int durationMs = 1200);
    QWidget *appearanceWidget() const override;

    // 键盘/自动测试入口：数字 1..9 对应九宫格。
    void activateKey(int number) override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    bool handleContentKey(QKeyEvent *evt) override;

private:
    ChessBoardCanvas *m_boardWidget = nullptr;
    QLabel *m_feedback = nullptr;
    QTimer *m_feedbackTimer = nullptr;

    void emitCell(int index);
};

#endif // CHESSPUZZLEVIEW_H
