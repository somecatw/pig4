#ifndef STUDYVIEW_H
#define STUDYVIEW_H

#include "puzzleui.h"

class QLabel;
class QTimer;
class StudyPanel;

// 书房门口密码器的事件表：
//   out: place     { slot, itemId }
//        take      { slot }
//        increment { index }
//        submit    {}
//   in:  setState  { slots: QStringList, digits: QVariantList, solved: bool }
//        feedback  { text, durationMs }
namespace StudyViewEvents
{
inline constexpr auto Place = "place";
inline constexpr auto Take = "take";
inline constexpr auto Increment = "increment";
inline constexpr auto Submit = "submit";
inline constexpr auto SetState = "setState";
inline constexpr auto Feedback = "feedback";
inline constexpr auto Slot = "slot";
inline constexpr auto ItemId = "itemId";
inline constexpr auto Index = "index";
inline constexpr auto Slots = "slots";
inline constexpr auto Digits = "digits";
inline constexpr auto Solved = "solved";
inline constexpr auto Text = "text";
inline constexpr auto DurationMs = "durationMs";
}

class StudyPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit StudyPuzzleView(QWidget *parent = nullptr);

    QWidget *appearanceWidget() const override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    void keyPressEvent(QKeyEvent *evt) override;

private:
    void setFeedback(const QString &text, int durationMs = 1200);

    StudyPanel *m_panel = nullptr;
    bool m_solved = false;
    QLabel *m_feedback = nullptr;
    QTimer *m_feedbackTimer = nullptr;
    QTimer *m_confirmTimer = nullptr;
};

#endif // STUDYVIEW_H
