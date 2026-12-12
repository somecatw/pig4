#ifndef RLUDVIEW_H
#define RLUDVIEW_H

#include "puzzleui.h"

class RludPanel;

// 2w_rlud 界面事件表：
//   out: increment { index 0..3 } / takeBattery {}
//   in:  setState { digits: QVariantList(4), groups: QVariantList(4),
//                   solved: bool, batteryTaken: bool }
namespace RludViewEvents
{
inline constexpr auto Increment = "increment";
inline constexpr auto TakeBattery = "takeBattery";
inline constexpr auto SetState = "setState";
inline constexpr auto Index = "index";
inline constexpr auto Digits = "digits";
inline constexpr auto Groups = "groups";
inline constexpr auto Solved = "solved";
inline constexpr auto BatteryTaken = "batteryTaken";
}

class RludPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit RludPuzzleView(QWidget *parent = nullptr);

    QWidget *appearanceWidget() const override;
    // 1..4 转动对应数字轮；5 在暗格露出时取走电池。
    void activateKey(int number) override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    void keyPressEvent(QKeyEvent *evt) override;

private:
    RludPanel *m_panel = nullptr;
    bool m_receivedState = false;
};

#endif // RLUDVIEW_H
