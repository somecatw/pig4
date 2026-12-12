#ifndef CUBEVIEW_H
#define CUBEVIEW_H

#include "puzzleui.h"

#include <QVector>

class CubeCanvas;
class QKeyEvent;
class QLabel;
class QTimer;

// 转动魔方机关 view 的事件表：
//   out: cell { index }（界面 1 的八个按键，按阅读顺序 0..7）, ok（界面 2/3 的按钮）
//   in:  setState { stage, pressed: [bool × 8] }, feedback { text, durationMs }
// stage: 0=九宫格，1=转动魔方，2=魔方复位。状态由 CubePuzzle 持有。
namespace CubeViewEvents
{
inline constexpr auto Cell = "cell";
inline constexpr auto Ok = "ok";
inline constexpr auto SetState = "setState";
inline constexpr auto Feedback = "feedback";
inline constexpr auto Index = "index";
inline constexpr auto Stage = "stage";
inline constexpr auto Pressed = "pressed";
inline constexpr auto Text = "text";
inline constexpr auto DurationMs = "durationMs";
} // namespace CubeViewEvents

class CubeView : public PuzzleView
{
    Q_OBJECT
public:
    explicit CubeView(QWidget *parent = nullptr);

    void setState(int stage, const QVector<bool> &pressed);
    void setFeedback(const QString &text, int durationMs = 1200);
    QWidget *appearanceWidget() const override;

    // 键盘/自动测试入口：1..8 对应八个按键，9 或回车对应界面 2/3 的按钮。
    void activateKey(int number) override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    bool handleContentKey(QKeyEvent *evt) override;

private:
    CubeCanvas *m_canvas = nullptr;
    QLabel *m_feedback = nullptr;
    QTimer *m_feedbackTimer = nullptr;

    void emitCell(int index);
    void emitOk();
};

#endif // CUBEVIEW_H
