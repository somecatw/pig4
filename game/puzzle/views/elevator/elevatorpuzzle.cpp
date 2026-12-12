#include "elevatorpuzzle.h"
#include "elevatorart.h"
#include "elevatorpanelview.h"

#include <QJsonArray>

namespace {

QStringList parseFloors(const QJsonObject &config)
{
    QStringList result;
    const QJsonArray floors = config.value("floors").toArray();
    for (const QJsonValue &v : floors) {
        const QString f = v.toString();
        if (!f.isEmpty())
            result.push_back(f);
    }
    if (result.isEmpty()) {
        return {QStringLiteral("1F"), QStringLiteral("2F"), QStringLiteral("3F"),
                QStringLiteral("4F"), QStringLiteral("5F"), QStringLiteral("6F")};
    }
    return result;
}

QString parsePrefixedFloor(const QString &marker, const QString &prefix)
{
    return marker.startsWith(prefix) ? marker.mid(prefix.size()) : QString();
}

int floorNumber(const QString &floor)
{
    if (!floor.endsWith(QLatin1Char('F')))
        return -1;
    bool ok = false;
    const int n = floor.left(floor.size() - 1).toInt(&ok);
    return ok ? n : -1;
}

// 奇数层只能到奇数层，偶数层只能到偶数层。
QStringList sameParityFloors(const QString &current, const QStringList &floors)
{
    const int n = floorNumber(current);
    if (n <= 0)
        return floors;
    const bool odd = (n % 2) == 1;
    QStringList out;
    for (const QString &floor : floors) {
        const int fn = floorNumber(floor);
        if (fn > 0 && ((fn % 2) == 1) == odd)
            out.push_back(floor);
    }
    return out;
}

} // namespace

ElevatorPanelPuzzle::ElevatorPanelPuzzle(const PuzzleDef &def,
                                         MeshActor *sprite,
                                         QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_floors(sameParityFloors(
          parsePrefixedFloor(def.marker, QStringLiteral("elevator_panel_")),
          parseFloors(def.config)))
    , m_currentFloor(parsePrefixedFloor(
          def.marker, QStringLiteral("elevator_panel_")))
{
}

void ElevatorPanelPuzzle::setReachableFloors(const QStringList &floors)
{
    m_floors = sameParityFloors(m_currentFloor, floors);
    applyWorldAppearance(m_sprite);
}

void ElevatorPanelPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(elevatorPanelImage(m_floors, m_currentFloor));
}

PuzzleView *ElevatorPanelPuzzle::createView(QWidget *parent)
{
    auto *view = new ElevatorPanelView(parent);
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(ElevatorViewEvents::SetPanel),
        {{QString::fromLatin1(ElevatorViewEvents::Floors), m_floors},
         {QString::fromLatin1(ElevatorViewEvents::CurrentFloor), m_currentFloor}}
    });

    connect(view, &PuzzleView::viewEvent, this,
            [this](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(ElevatorViewEvents::Floor)) {
            emit floorSelected(event.payload.value(
                QString::fromLatin1(ElevatorViewEvents::FloorId)).toString());
            return;
        }
        if (event.type == QLatin1String(ElevatorViewEvents::OpenDoor))
            emit openDoorRequested();
    });
    return view;
}

ElevatorCallPuzzle::ElevatorCallPuzzle(const PuzzleDef &def,
                                       MeshActor *sprite,
                                       QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_floorId(parsePrefixedFloor(
          def.marker, QStringLiteral("call_elevator_")))
{
}

void ElevatorCallPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(elevatorCallButtonImage());
}

QImage initialElevatorPanelImage(const PuzzleDef &def)
{
    return elevatorPanelImage(
        sameParityFloors(
            parsePrefixedFloor(def.marker, QStringLiteral("elevator_panel_")),
            parseFloors(def.config)),
        parsePrefixedFloor(def.marker, QStringLiteral("elevator_panel_")));
}

QImage initialElevatorCallImage()
{
    return elevatorCallButtonImage();
}

Puzzle *createElevatorPanelPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new ElevatorPanelPuzzle(def, sprite);
}

Puzzle *createElevatorCallPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new ElevatorCallPuzzle(def, sprite);
}
