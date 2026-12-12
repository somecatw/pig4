#ifndef FOURCOLORVIEW_H
#define FOURCOLORVIEW_H

#include "puzzleui.h"

class FourColorPanel;

// 4wcolor 幻方界面事件表：
//   out: increment { index }
//   in:  setState  { board: QVariantList(9), colors: QStringList(10 个 #RRGGBB) }
namespace FourColorViewEvents
{
inline constexpr auto Increment = "increment";
inline constexpr auto SetState = "setState";
inline constexpr auto Index = "index";
inline constexpr auto Board = "board";
inline constexpr auto Colors = "colors";
}

class FourColorPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit FourColorPuzzleView(QWidget *parent = nullptr);

    QWidget *appearanceWidget() const override;
    // 键盘 1..9 选择对应格子并递增，方便调试和键盘操作。
    void activateKey(int number) override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    void keyPressEvent(QKeyEvent *evt) override;

private:
    FourColorPanel *m_panel = nullptr;
};

#endif // FOURCOLORVIEW_H
