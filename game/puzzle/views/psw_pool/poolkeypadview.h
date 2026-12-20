#ifndef POOLKEYPADVIEW_H
#define POOLKEYPADVIEW_H

#include "keypad/keypadview.h"

// 游泳池密码器的事件表：
//   out: digit { value }（复用 KeypadViewEvents）
//        click {}
//   in:  setState { unlocked, hidden, cardTaken, animate }
//        pressed / feedback（复用 KeypadViewEvents）
namespace PoolKeypadViewEvents
{
inline constexpr auto Click = "click";
inline constexpr auto SetState = "setState";
inline constexpr auto Unlocked = "unlocked";
inline constexpr auto Hidden = "hidden";
inline constexpr auto CardTaken = "cardTaken";
inline constexpr auto Animate = "animate";
}

// 九宫格和 303 共用，泳池增加滑盖和取卡。
class PoolKeypadView : public KeypadPuzzleView
{
    Q_OBJECT
public:
    explicit PoolKeypadView(QWidget *parent = nullptr);
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
};

#endif // POOLKEYPADVIEW_H
