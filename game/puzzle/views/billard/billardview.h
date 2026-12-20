#ifndef BILLARDVIEW_H
#define BILLARDVIEW_H

#include "puzzleui.h"

#include <QStringList>

class BillardPanel;
class QLabel;
class QTimer;

// m9 只把点击位置交给机关，字母及防蒙判定由机关处理。
namespace BillardViewEvents
{
inline constexpr auto Click = "click";
inline constexpr auto Open = "open";
inline constexpr auto Collect = "collect";
inline constexpr auto SetState = "setState";
inline constexpr auto Wrong = "wrong";
inline constexpr auto Words = "words";
inline constexpr auto Row = "row";
inline constexpr auto Col = "col";
}

class BillardPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit BillardPuzzleView(QWidget *parent = nullptr);

    QWidget *appearanceWidget() const override;
    int backdropOpacity() const override { return 155; }

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    void keyPressEvent(QKeyEvent *evt) override;

private:
    BillardPanel *m_panel = nullptr;
    QLabel *m_feedback = nullptr;
    QTimer *m_flashTimer = nullptr;
};

#endif // BILLARDVIEW_H
