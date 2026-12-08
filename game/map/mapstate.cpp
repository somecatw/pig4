#include "mapstate.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QStringList>
#include <algorithm>
#include <utility>

MapState::MapState(QObject *parent)
    : QObject(parent)
{
}

bool MapState::isVisited(const QString &roomId) const
{
    return m_visitedRooms.contains(roomId);
}

void MapState::markVisited(const QString &roomId)
{
    if (roomId.isEmpty() || m_visitedRooms.contains(roomId))
        return;
    m_visitedRooms.insert(roomId);
    emit roomVisited(roomId);
    emit stateChanged();
}

void MapState::clear()
{
    if (m_visitedRooms.isEmpty())
        return;
    m_visitedRooms.clear();
    emit stateChanged();
}

QJsonObject MapState::saveState() const
{
    QStringList rooms = m_visitedRooms.values();
    std::sort(rooms.begin(), rooms.end());

    QJsonArray visited;
    for (const QString &room : rooms)
        visited.append(room);

    QJsonObject state;
    state.insert(QStringLiteral("visitedRooms"), visited);
    return state;
}

void MapState::restoreState(const QJsonObject &state)
{
    QSet<QString> restored;
    for (const QJsonValue &value :
         state.value(QStringLiteral("visitedRooms")).toArray()) {
        const QString roomId = value.toString();
        if (!roomId.isEmpty())
            restored.insert(roomId);
    }
    if (restored == m_visitedRooms)
        return;
    m_visitedRooms = std::move(restored);
    emit stateChanged();
}
