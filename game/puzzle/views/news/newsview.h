#ifndef NEWSVIEW_H
#define NEWSVIEW_H

#include "puzzleui.h"

class NewsCanvas;

// 齿轮机关 view 的事件表：
//   out: press { index }
//   in:  state { northIndex, solved, pressed }
namespace NewsViewEvents
{
inline constexpr auto Press = "press";
inline constexpr auto State = "state";
inline constexpr auto Index = "index";
inline constexpr auto NorthIndex = "northIndex";
inline constexpr auto Solved = "solved";
inline constexpr auto Pressed = "pressed";
} // namespace NewsViewEvents

class NewsView : public PuzzleView
{
    Q_OBJECT
public:
    explicit NewsView(QWidget *parent = nullptr);

    QWidget *appearanceWidget() const override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

private:
    NewsCanvas *m_canvas = nullptr;
};

#endif // NEWSVIEW_H
