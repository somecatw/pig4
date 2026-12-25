#ifndef LIFESONGVIEW_H
#define LIFESONGVIEW_H

#include "puzzleui.h"

#include <QVector>

class LifesongPanel;

// 生命之歌机关的事件表：
//   out: place { slot, itemId } / take { slot } / increment { index }
//   in:  setState { topShard, bottomShard, digits, solved }
namespace LifesongViewEvents
{
inline constexpr auto Place = "place";
inline constexpr auto Take = "take";
inline constexpr auto Increment = "increment";
inline constexpr auto SetState = "setState";
inline constexpr auto Slot = "slot";
inline constexpr auto Index = "index";
inline constexpr auto ItemId = "itemId";
inline constexpr auto TopShard = "topShard";
inline constexpr auto BottomShard = "bottomShard";
inline constexpr auto Digits = "digits";
inline constexpr auto Solved = "solved";
}

class LifesongView : public PuzzleView
{
    Q_OBJECT
public:
    explicit LifesongView(QWidget *parent = nullptr);

    void activateKey(int number) override;
    QWidget *appearanceWidget() const override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

private:
    LifesongPanel *m_panel = nullptr;

    void applyState(const QString &topShard, const QString &bottomShard,
                    const QVector<int> &digits);
};

#endif // LIFESONGVIEW_H
