#ifndef BILLARDVIEW_H
#define BILLARDVIEW_H

#include "puzzleui.h"

#include <QStringList>

class BillardPanel;
class QTimer;

// 台球室 4×4 单词面板的事件表：
//   out: click { row, col, letter }
//   in:  setWords { words: QStringList }
namespace BillardViewEvents
{
inline constexpr auto Click = "click";
inline constexpr auto SetWords = "setWords";
inline constexpr auto Words = "words";
inline constexpr auto Row = "row";
inline constexpr auto Col = "col";
inline constexpr auto Letter = "letter";
}

class BillardPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit BillardPuzzleView(QWidget *parent = nullptr);

    QWidget *appearanceWidget() const override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    void keyPressEvent(QKeyEvent *evt) override;

private:
    BillardPanel *m_panel = nullptr;
    QTimer *m_flashTimer = nullptr;
};

#endif // BILLARDVIEW_H
