#ifndef POOLKEYPADVIEW_H
#define POOLKEYPADVIEW_H

#include "puzzleui.h"

class PoolPanel;
class QLabel;
class QTimer;
class QToolButton;

// 游泳池密码器的事件表：
//   out: digit { value }（复用 KeypadViewEvents）
//        click {}
//   in:  setState { unlocked, cardTaken, animate }
//        feedback { text, durationMs }（复用 KeypadViewEvents）
namespace PoolKeypadViewEvents
{
inline constexpr auto Click = "click";
inline constexpr auto SetState = "setState";
inline constexpr auto Unlocked = "unlocked";
inline constexpr auto CardTaken = "cardTaken";
inline constexpr auto Animate = "animate";
}

// 3×3 数字密码器。密码正确后柜门向左滑开，露出门禁卡；点击面板
// 只发出一个通用 click 事件，由 puzzle 判断当前状态和奖励。
class PoolKeypadView : public PuzzleView
{
    Q_OBJECT
public:
    explicit PoolKeypadView(QWidget *parent = nullptr);

    void activateKey(int number) override;

    QWidget *appearanceWidget() const override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    void keyPressEvent(QKeyEvent *evt) override;

private:
    PoolPanel *m_panel = nullptr;
    QLabel *m_feedback = nullptr;
    QToolButton *m_keys[9] = {};
    QTimer *m_feedbackTimer = nullptr;

    void applyState(bool unlocked, bool cardTaken, bool animate);
    void setFeedback(const QString &text, int durationMs = 900);
};

#endif // POOLKEYPADVIEW_H
