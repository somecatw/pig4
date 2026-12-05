#ifndef ELEVATORSYSTEM_H
#define ELEVATORSYSTEM_H

#include <QMetaObject>
#include <QObject>
#include <QString>
#include "transform.h"

class Camera;
class Door;
class Puzzle;
class PuzzleView;
class RoomManager;

// 电梯运行控制器：绑定外呼按钮与选层面板，处理关门等待、跨层相对传送和到站开门。
class ElevatorSystem : public QObject
{
    Q_OBJECT
public:
    explicit ElevatorSystem(RoomManager *roomManager, Camera *camera,
                            QObject *parent = nullptr);

    void bindPuzzles();

    // 返回 false 表示电梯正在运行中、拒绝打开选层面板。
    bool canOpenPuzzle(Puzzle *puzzle);
    void attachOpenPanel(Puzzle *puzzle, PuzzleView *view);
    void detachOpenPanel();

signals:
    void closePanelRequested();
    void noticeRequested(const QString &text, int durationMs);
    void arrivalTeleported(const Transform &newCameraWorld,
                           const QString &destinationRoomId);

private:
    Door *elevatorDoor(const QString &roomId, const QString &floorId) const;
    void onFloorSelected(const QString &floorId);
    void onOpenDoorRequested();
    void onCallRequested(const QString &roomId, const QString &floorId);
    void finishTravel();

    RoomManager *m_roomManager = nullptr;
    Camera *m_camera = nullptr;
    Puzzle *m_activePanel = nullptr;
    PuzzleView *m_activeView = nullptr;
    QMetaObject::Connection m_floorConn;
    QMetaObject::Connection m_openConn;

    bool m_travelActive = false;
    Transform m_sourceWorld;
    Transform m_destWorld;
    QString m_destRoomId;
    QString m_destFloor;
};

#endif // ELEVATORSYSTEM_H
