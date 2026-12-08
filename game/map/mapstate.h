#ifndef MAPSTATE_H
#define MAPSTATE_H

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QString>

// 小地图的持久状态。现阶段只记录访问过的房间；后续会在这里加入门状态
// 和基于房间可达性的渲染裁剪。变化通过信号通知观察者。
class MapState : public QObject
{
    Q_OBJECT
public:
    explicit MapState(QObject *parent = nullptr);

    bool isVisited(const QString &roomId) const;
    void markVisited(const QString &roomId);
    const QSet<QString> &visitedRooms() const { return m_visitedRooms; }
    void clear();

    QJsonObject saveState() const;
    void restoreState(const QJsonObject &state);

signals:
    void roomVisited(const QString &roomId);
    void stateChanged();

private:
    QSet<QString> m_visitedRooms;
};

#endif // MAPSTATE_H
