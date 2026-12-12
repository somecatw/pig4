#ifndef ROOMLIGHTING_H
#define ROOMLIGHTING_H

#include <QObject>

class QTimer;
class Room;

// 双套烘焙房间的放电光照：通电时在不规则闪烁表驱动下，
// 把房间静态网格在 normal / *_lit 材质之间硬切；断电立刻回 normal。
// 电光闪烁本身是阶梯的，不做逐像素交叉淡入。
class RoomLighting : public QObject
{
    Q_OBJECT
public:
    explicit RoomLighting(Room *room, QObject *parent = nullptr);

    bool hasPairs() const;
    bool powered() const { return m_powered; }

    void setPowered(bool powered);
    void applyLit(bool lit);

private:
    void tick();

    Room *m_room = nullptr;
    QTimer *m_timer = nullptr;
    bool m_powered = false;
    bool m_lit = false;
    quint32 m_seed = 0x9e3779b9u;
};

#endif // ROOMLIGHTING_H
