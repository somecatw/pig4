#ifndef DOUDIZHUVIEW_H
#define DOUDIZHUVIEW_H

#include "puzzleui.h"

class DoudizhuCanvas;

// 台面 view 的事件表：
//   out: play { indices } / pass {} / difficulty { hard }
//   in:  state { 下面这组字段 }
namespace DoudizhuViewEvents
{
inline constexpr auto Play = "play";
inline constexpr auto Pass = "pass";
inline constexpr auto Difficulty = "difficulty";
inline constexpr auto State = "state";
inline constexpr auto Indices = "indices";
inline constexpr auto Hard = "hard";
inline constexpr auto PlayerAlive = "playerAlive";
inline constexpr auto ComputerAlive = "computerAlive";
inline constexpr auto HasLastPlay = "hasLastPlay";
inline constexpr auto LastPlayByPlayer = "lastPlayByPlayer";
inline constexpr auto LastPlayCount = "lastPlayCount";
inline constexpr auto LastPlay0 = "lastPlay0";
inline constexpr auto LastPlay1 = "lastPlay1";
inline constexpr auto Responding = "responding";
inline constexpr auto ActiveSize = "activeSize";
inline constexpr auto ActiveRank = "activeRank";
inline constexpr auto AiPassed = "aiPassed";
inline constexpr auto GearUnlocked = "gearUnlocked";
inline constexpr auto Result = "result";
} // namespace DoudizhuViewEvents

class DoudizhuView : public PuzzleView
{
    Q_OBJECT
public:
    explicit DoudizhuView(QWidget *parent = nullptr);

    QWidget *appearanceWidget() const override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

private:
    DoudizhuCanvas *m_canvas = nullptr;
};

#endif // DOUDIZHUVIEW_H
