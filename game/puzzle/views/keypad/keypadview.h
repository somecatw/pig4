#ifndef KEYPADVIEW_H
#define KEYPADVIEW_H

#include "puzzleui.h"
#include "keypadart.h"
#include <QLabel>

class QToolButton;

// 数字键盘 view 的事件表：
//   out: digit { value }
//   in:  pressed { value } 已按下的数字串，空串让所有按键弹起
namespace KeypadViewEvents
{
inline constexpr auto Digit = "digit";
inline constexpr auto Pressed = "pressed";
inline constexpr auto Value = "value";
} // namespace KeypadViewEvents

// 3×3 数字键盘视图。
class KeypadPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit KeypadPuzzleView(QWidget *parent = nullptr, KeypadTheme theme = KeypadTheme::Brown);

    void activateKey(int number) override;
    QWidget *appearanceWidget() const override { return m_panel; }

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    void keyPressEvent(QKeyEvent *evt) override;

    // 面板本体不动，按键和底图作为一个整体可滑开。
    QLabel *m_panel = nullptr;
    QLabel *m_face = nullptr;

private:
    KeypadTheme m_theme;
    QToolButton *m_keys[9] = {};
};

#endif // KEYPADVIEW_H
