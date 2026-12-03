#ifndef LIFESONGVIEW_H
#define LIFESONGVIEW_H

#include "puzzleui.h"

#include <QVector>

class LifesongPanel;
class QLabel;
class QTimer;

// 生命之歌机关的事件表：
//   out: place { slot, itemId } / take { slot } / increment { index }
//   in:  setState { topShard, bottomShard, digits }
//        feedback { text, durationMs }
namespace LifesongViewEvents
{
inline constexpr auto Place = "place";
inline constexpr auto Take = "take";
inline constexpr auto Increment = "increment";
inline constexpr auto SetState = "setState";
inline constexpr auto Feedback = "feedback";
inline constexpr auto Slot = "slot";
inline constexpr auto Index = "index";
inline constexpr auto ItemId = "itemId";
inline constexpr auto TopShard = "topShard";
inline constexpr auto BottomShard = "bottomShard";
inline constexpr auto Digits = "digits";
inline constexpr auto Text = "text";
inline constexpr auto DurationMs = "durationMs";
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
    QLabel *m_feedback = nullptr;
    QTimer *m_feedbackTimer = nullptr;

    void applyState(const QString &topShard, const QString &bottomShard,
                    const QVector<int> &digits);
    void setFeedback(const QString &text, int durationMs = 1200);
};

#endif // LIFESONGVIEW_H
