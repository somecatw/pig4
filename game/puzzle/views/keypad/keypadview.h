#ifndef KEYPADVIEW_H
#define KEYPADVIEW_H

#include "puzzleui.h"

class QLabel;
class QTimer;
class QToolButton;

// 数字键盘 view 的事件表：
//   out: digit { value }
//   in:  feedback { text, durationMs }
namespace KeypadViewEvents
{
inline constexpr auto Digit = "digit";
inline constexpr auto Feedback = "feedback";
inline constexpr auto Value = "value";
inline constexpr auto Text = "text";
inline constexpr auto DurationMs = "durationMs";
} // namespace KeypadViewEvents

// 3×3 数字键盘视图。
class KeypadPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit KeypadPuzzleView(QWidget *parent = nullptr);

    void setFeedback(const QString &text, int durationMs = 900);
    void activateKey(int number) override;
    QWidget *appearanceWidget() const override { return m_panel; }

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    void keyPressEvent(QKeyEvent *evt) override;

private:
    QWidget *m_panel = nullptr;
    QLabel *m_feedback = nullptr;
    QToolButton *m_keys[9] = {};
    QTimer *m_feedbackTimer = nullptr;
};

#endif // KEYPADVIEW_H
