#ifndef ELECTROPANELVIEW_H
#define ELECTROPANELVIEW_H

#include "puzzleui.h"

class ElectroPanelWidget;

// 2x4 放电面板 view 的事件表：
//   out: toggle { index }
//   in:  state  { bits, solved }
namespace ElectroPanelViewEvents
{
inline constexpr auto Toggle = "toggle";
inline constexpr auto State = "state";
inline constexpr auto Index = "index";
inline constexpr auto Bits = "bits";
inline constexpr auto Solved = "solved";
} // namespace ElectroPanelViewEvents

class ElectroPanelView : public PuzzleView
{
    Q_OBJECT
public:
    explicit ElectroPanelView(QWidget *parent = nullptr);

    QWidget *appearanceWidget() const override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

private:
    ElectroPanelWidget *m_panel = nullptr;
};

#endif // ELECTROPANELVIEW_H
