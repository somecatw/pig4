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

} // namespace

ElevatorPanelPuzzle::ElevatorPanelPuzzle(const PuzzleDef &def,
                                         MeshActor *sprite,
                                         QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_floors(parseFloors(def.config))
    , m_currentFloor(parsePrefixedFloor(
          def.marker, QStringLiteral("elevator_panel_")))
{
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
        parseFloors(def.config),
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
