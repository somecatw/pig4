#include "elevatorsystem.h"

#include "door.h"
#include "doorsystem.h"
#include "elevator/elevatorpanelview.h"
#include "elevator/elevatorpuzzle.h"
#include "gameobject.h"
#include "room.h"
#include "roommanager.h"

#include <QDebug>
#include <QTimer>

ElevatorSystem::ElevatorSystem(RoomManager *roomManager, Camera *camera,
                               QObject *parent)
    : QObject(parent)
    , m_roomManager(roomManager)
    , m_camera(camera)
{
}

void ElevatorSystem::bindPuzzles()
{
    if (m_roomManager == nullptr)
        return;

    for (Puzzle *puzzle : m_roomManager->puzzles()) {
        if (auto *call = qobject_cast<ElevatorCallPuzzle *>(puzzle)) {
            connect(call, &ElevatorCallPuzzle::callRequested, this,
                    [this, call] {
                onCallRequested(call->roomId(), call->floorId());
            });
        }
    }
}

bool ElevatorSystem::canOpenPuzzle(Puzzle *puzzle)
{
    if (m_travelActive && qobject_cast<ElevatorPanelPuzzle *>(puzzle) != nullptr) {
        emit noticeRequested(QStringLiteral("电梯运行中……"), 900);
        return false;
    }
    return true;
}

void ElevatorSystem::attachOpenPanel(Puzzle *puzzle, PuzzleView *view)
{
    detachOpenPanel();
    auto *panel = qobject_cast<ElevatorPanelPuzzle *>(puzzle);
    if (panel == nullptr)
        return;

    m_activePanel = panel;
    m_activeView = view;
    m_floorConn = connect(panel, &ElevatorPanelPuzzle::floorSelected,
                          this, &ElevatorSystem::onFloorSelected);
    m_openConn = connect(panel, &ElevatorPanelPuzzle::openDoorRequested,
                         this, &ElevatorSystem::onOpenDoorRequested);
}

void ElevatorSystem::detachOpenPanel()
{
    if (m_floorConn) {
        disconnect(m_floorConn);
        m_floorConn = {};
    }
    if (m_openConn) {
        disconnect(m_openConn);
        m_openConn = {};
    }
    m_activePanel = nullptr;
    m_activeView = nullptr;
}

Door *ElevatorSystem::elevatorDoor(const QString &roomId,
                                   const QString &floorId) const
{
    if (m_roomManager == nullptr || roomId.isEmpty() || floorId.isEmpty())
        return nullptr;
    return m_roomManager->doorSystem()->findDoor(
        roomId, floorId + QStringLiteral("_elevator"));
}

void ElevatorSystem::onFloorSelected(const QString &floorId)
{
    auto *panel = qobject_cast<ElevatorPanelPuzzle *>(m_activePanel);
    if (panel == nullptr || m_roomManager == nullptr || m_camera == nullptr)
        return;
    if (m_travelActive)
        return;

    auto showError = [this](const QString &text) {
        if (auto *view = qobject_cast<ElevatorPanelView *>(m_activeView)) {
            view->applyEvent(PuzzleViewEvent{
                QString::fromLatin1(ElevatorViewEvents::Feedback),
                {{QString::fromLatin1(ElevatorViewEvents::Text), text},
                 {QString::fromLatin1(ElevatorViewEvents::DurationMs), 1200}}
            });
        }
    };

    MeshActor *source = panel->sprite();
    if (source == nullptr) {
        showError(QStringLiteral("电梯面板没有锚点。"));
        return;
    }

    const QString destinationId = QStringLiteral("elevator_panel_") + floorId;
    InteractTarget *destination =
        m_roomManager->findInteractableById(destinationId);
    if (destination == nullptr || destination->sprite == nullptr) {
        showError(QStringLiteral("电梯暂时无法到达 ") + floorId);
        return;
    }
    if (destination->sprite == source) {
        showError(QStringLiteral("已经在这一层了。"));
        return;
    }

    const QString sourceRoom = panel->roomId();
    const QString sourceFloor = panel->currentFloor();

    m_travelActive = true;
    m_sourceWorld = source->getGlobalTransform();
    m_destWorld = destination->sprite->getGlobalTransform();
    m_destRoomId = destination->room != nullptr
        ? destination->room->def.id : QString();
    m_destFloor = floorId;

    if (Door *sourceDoor = elevatorDoor(sourceRoom, sourceFloor))
        sourceDoor->close();

    emit closePanelRequested();
    emit noticeRequested(QStringLiteral("电梯运行中……"), 900);

    qDebug() << "elevator departing:" << sourceFloor << "->" << floorId
             << "room" << sourceRoom;
    QTimer::singleShot(700, this, &ElevatorSystem::finishTravel);
}

void ElevatorSystem::finishTravel()
{
    if (!m_travelActive || m_roomManager == nullptr || m_camera == nullptr)
        return;
    m_travelActive = false;

    emit closePanelRequested();

    const Transform cameraWorld = m_camera->getGlobalTransform();
    const Transform local = cameraWorld * m_sourceWorld.inverseTransform();
    const Transform newWorld = local * m_destWorld;

    Room *destRoom = m_destRoomId.isEmpty()
        ? m_roomManager->roomAt(newWorld.translation)
        : m_roomManager->room(m_destRoomId);
    const QString roomId = destRoom != nullptr ? destRoom->def.id : QString();

    emit arrivalTeleported(newWorld, roomId);

    if (destRoom != nullptr) {
        if (Door *door = elevatorDoor(destRoom->def.id, m_destFloor)) {
            door->openTemporarily(5.0f);
            qDebug() << "elevator arrival opens door:" << m_destFloor
                     << destRoom->def.id;
        }
    }

    emit noticeRequested(
        QStringLiteral("电梯到了 ") + m_destFloor + QStringLiteral("。"), 2200);
}

void ElevatorSystem::onOpenDoorRequested()
{
    auto *panel = qobject_cast<ElevatorPanelPuzzle *>(m_activePanel);
    if (panel == nullptr || m_roomManager == nullptr || m_travelActive)
        return;

    const QString roomId = panel->roomId();
    const QString floorId = panel->currentFloor();
    if (floorId.isEmpty())
        return;

    Door *door = elevatorDoor(roomId, floorId);
    emit closePanelRequested();
    if (door == nullptr) {
        emit noticeRequested(QStringLiteral("电梯门没有响应。"), 2200);
        return;
    }
    door->openTemporarily(5.0f);
    emit noticeRequested(QStringLiteral("电梯门开了。"), 2200);
}

void ElevatorSystem::onCallRequested(const QString &roomId,
                                     const QString &floorId)
{
    if (floorId.isEmpty())
        return;

    Door *door = elevatorDoor(roomId, floorId);
    if (door == nullptr) {
        emit noticeRequested(QStringLiteral("电梯门没有响应。"), 2200);
        return;
    }
    door->openTemporarily(5.0f);
    emit noticeRequested(QStringLiteral("电梯门开了。"), 2200);
    qDebug() << "elevator call:" << roomId << floorId;
}
