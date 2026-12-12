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

    QList<ElevatorPanelPuzzle *> panels;
    for (Puzzle *puzzle : m_roomManager->puzzles()) {
        if (auto *call = qobject_cast<ElevatorCallPuzzle *>(puzzle)) {
            connect(call, &ElevatorCallPuzzle::callRequested, this,
                    [this, call] {
                onCallRequested(call->roomId(), call->floorId());
            });
        } else if (auto *panel = qobject_cast<ElevatorPanelPuzzle *>(puzzle)) {
            panels.push_back(panel);
        }
    }

    QStringList installed;
    for (ElevatorPanelPuzzle *panel : panels) {
        if (!panel->currentFloor().isEmpty())
            installed.push_back(panel->currentFloor());
    }
    for (ElevatorPanelPuzzle *panel : panels) {
        QStringList reachable;
        for (const QString &floor : panel->floors()) {
            if (installed.contains(floor))
                reachable.push_back(floor);
        }
        // 本层一定在列表里，即使配置漏写了自己。
        if (!panel->currentFloor().isEmpty()
            && !reachable.contains(panel->currentFloor()))
            reachable.push_back(panel->currentFloor());
        panel->setReachableFloors(reachable);
    }
}

bool ElevatorSystem::canOpenPuzzle(Puzzle *puzzle)
{
    const bool isElevator = qobject_cast<ElevatorPanelPuzzle *>(puzzle) != nullptr
        || qobject_cast<ElevatorCallPuzzle *>(puzzle) != nullptr;
    if (m_disabled && isElevator) {
        emit noticeRequested(m_disabledNotice, 1800);
        return false;
    }
    if (m_travelActive && qobject_cast<ElevatorPanelPuzzle *>(puzzle) != nullptr) {
        emit noticeRequested(QStringLiteral("电梯运行中……"), 900);
        return false;
    }
    return true;
}

void ElevatorSystem::bindEvents()
{
    if (m_roomManager == nullptr)
        return;

    const ElevatorDef &def = m_roomManager->building().elevator;
    m_disabledNotice = def.disabledNotice;
    for (const QString &event : def.disableEvents)
        m_roomManager->events().on(event, [this] { setDisabled(true); });
    for (const QString &event : def.enableEvents)
        m_roomManager->events().on(event, [this] { setDisabled(false); });
}

void ElevatorSystem::setDisabled(bool disabled)
{
    if (m_disabled == disabled)
        return;
    m_disabled = disabled;
    if (disabled)
        emit closePanelRequested();
    qDebug() << "elevator" << (disabled ? "disabled" : "enabled");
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

void ElevatorSystem::reset()
{
    detachOpenPanel();
    m_travelActive = false;
    m_disabled = false;
    m_sourceWorld = Transform();
    m_destWorld = Transform();
    m_destRoomId.clear();
    m_destFloor.clear();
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
    if (m_disabled) {
        showError(m_disabledNotice);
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
    const int from = sourceFloor.endsWith(QLatin1Char('F'))
        ? sourceFloor.left(sourceFloor.size() - 1).toInt() : 0;
    const int to = floorId.endsWith(QLatin1Char('F'))
        ? floorId.left(floorId.size() - 1).toInt() : 0;
    if (from > 0 && to > 0 && (from % 2) != (to % 2)) {
        showError((from % 2)
            ? QStringLiteral("从奇数层只能到奇数层。")
            : QStringLiteral("从偶数层只能到偶数层。"));
        return;
    }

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
    if (m_disabled) {
        emit noticeRequested(m_disabledNotice, 1800);
        return;
    }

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
    if (m_disabled) {
        emit noticeRequested(m_disabledNotice, 1800);
        return;
    }

    Door *door = elevatorDoor(roomId, floorId);
    if (door == nullptr) {
        emit noticeRequested(QStringLiteral("电梯门没有响应。"), 2200);
        return;
    }
    door->openTemporarily(5.0f);
    emit noticeRequested(QStringLiteral("电梯门开了。"), 2200);
    qDebug() << "elevator call:" << roomId << floorId;
}
