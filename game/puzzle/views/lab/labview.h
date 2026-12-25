#ifndef LABVIEW_H
#define LABVIEW_H

#include "puzzleui.h"

#include <QVector>

class LabPanel;

// 八数码华容道的事件表：
//   out: slide { index } / reset {} / swipe { itemId }（点击时留空，拖放时传实际道具）
//   in:  setState { board: [int x9], readerOpen: bool }
namespace LabViewEvents
{
inline constexpr auto Slide = "slide";
inline constexpr auto Reset = "reset";
inline constexpr auto Swipe = "swipe";
inline constexpr auto SetState = "setState";
inline constexpr auto Index = "index";
inline constexpr auto Board = "board";
inline constexpr auto ReaderOpen = "readerOpen";
inline constexpr auto ItemId = "itemId";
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
    bool m_firstState = true;

    void applyState(const QVector<int> &board, bool readerOpen);
};

#endif // LABVIEW_H
