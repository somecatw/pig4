#ifndef ELEVATORPANELVIEW_H
#define ELEVATORPANELVIEW_H

#include "puzzleui.h"

#include <QStringList>

class QKeyEvent;
class QToolButton;

// 电梯选层 view 的事件表：
//   out: floor { floorId }, openDoor { }
//   in:  setPanel { floors, currentFloor }
namespace ElevatorViewEvents
{
inline constexpr auto Floor = "floor";
inline constexpr auto OpenDoor = "openDoor";
inline constexpr auto SetPanel = "setPanel";
inline constexpr auto FloorId = "floorId";
inline constexpr auto Floors = "floors";
inline constexpr auto CurrentFloor = "currentFloor";
} // namespace ElevatorViewEvents

// 电梯选层面板。楼层按钮和世界里的电梯 panel 共用 elevatorPanelImage()。
class ElevatorPanelView : public PuzzleView
{
    Q_OBJECT
public:
    explicit ElevatorPanelView(QWidget *parent = nullptr);

    void activateKey(int number) override;
    QWidget *appearanceWidget() const override { return m_panel; }

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    void keyPressEvent(QKeyEvent *evt) override;

private:
    QWidget *m_panel = nullptr;
    QToolButton *m_buttons[6] = {};
    QToolButton *m_openButton = nullptr;
    QStringList m_floors; // 可到达楼层；六个按钮始终显示

    void setFloors(const QStringList &floors);
    void emitFloor(const QString &floorId);
    void emitOpenDoor();
};

#endif // ELEVATORPANELVIEW_H
