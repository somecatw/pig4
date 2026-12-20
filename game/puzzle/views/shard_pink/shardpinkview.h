#ifndef SHARDPINKVIEW_H
#define SHARDPINKVIEW_H

#include "puzzleui.h"

// 粉色碎片槽 view 的事件表：
//   out: take {}, drop { itemId }
//   in:  setState { filled, itemId }
namespace ShardPinkViewEvents
{
inline constexpr auto Take = "take";
inline constexpr auto Drop = "drop";
inline constexpr auto SetState = "setState";
inline constexpr auto Filled = "filled";
inline constexpr auto ItemId = "itemId";
} // namespace ShardPinkViewEvents

// 粉色碎片槽：一个可点击取走 / 拖入放回的三角凹槽。
class ShardPinkPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit ShardPinkPuzzleView(QWidget *parent = nullptr);

    QWidget *appearanceWidget() const override { return m_panel; }

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

private:
    QWidget *m_panel = nullptr;
    bool m_filled = false;
    QString m_itemId;

    void refresh();
};

#endif // SHARDPINKVIEW_H
