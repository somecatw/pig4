#ifndef LABVIEW_H
#define LABVIEW_H

#include "puzzleui.h"

#include <QVector>

class LabPanel;
class QLabel;
class QTimer;

// 八数码华容道的事件表：
//   out: slide { index } / reset {} / swipe {}
//   in:  setState { board: [int x9], readerOpen: bool }
//        feedback { text, durationMs }
namespace LabViewEvents
{
inline constexpr auto Slide = "slide";
inline constexpr auto Reset = "reset";
inline constexpr auto Swipe = "swipe";
inline constexpr auto SetState = "setState";
inline constexpr auto Feedback = "feedback";
inline constexpr auto Index = "index";
inline constexpr auto Board = "board";
inline constexpr auto ReaderOpen = "readerOpen";
inline constexpr auto ItemId = "itemId";
inline constexpr auto Text = "text";
inline constexpr auto DurationMs = "durationMs";
}

class LabView : public PuzzleView
{
    Q_OBJECT
public:
    explicit LabView(QWidget *parent = nullptr);

    void activateKey(int number) override;
    QWidget *appearanceWidget() const override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

private:
    LabPanel *m_panel = nullptr;
    QLabel *m_feedback = nullptr;
    QTimer *m_feedbackTimer = nullptr;
    bool m_firstState = true;

    void applyState(const QVector<int> &board, bool readerOpen);
    void setFeedback(const QString &text, int durationMs = 1400);
};

#endif // LABVIEW_H
