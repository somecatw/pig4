#ifndef GYMVIEW_H
#define GYMVIEW_H

#include "puzzleui.h"

class GymPanel;

// 健身室幻方机关的事件表：
//   out: increment { index }
//   in:  setBoard  { board: QVariantList(9) }
namespace GymViewEvents
{
inline constexpr auto Increment = "increment";
inline constexpr auto SetBoard = "setBoard";
inline constexpr auto Index = "index";
inline constexpr auto Board = "board";
}

class GymPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit GymPuzzleView(QWidget *parent = nullptr);

    QWidget *appearanceWidget() const override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    void keyPressEvent(QKeyEvent *evt) override;

private:
    GymPanel *m_panel = nullptr;
};

#endif // GYMVIEW_H
