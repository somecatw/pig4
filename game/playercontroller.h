#ifndef PLAYERCONTROLLER_H
#define PLAYERCONTROLLER_H

#include <QList>
#include <QPoint>
#include <QString>
#include <optional>
#include "mathbase.h"
#include "transform.h"

class Camera;
class QKeyEvent;
class QMouseEvent;
class RoomManager;
class Stage3D;
struct InteractTarget;
struct PortalDef;

// 构造世界坐标系下从 pos 看向 target 的相机变换（世界 Y 轴向下）。
Transform lookAtTransform(const Vec3 &pos, const Vec3 &target);

// 玩家移动、鼠标视角、碰撞落地与翻窗平滑过场。
class PlayerController
{
public:
    static constexpr float EyeHeight = 500.0f;

    void resetInput();
    void stopMotion();

    // 返回 true 表示该按键已被移动/跳跃消费。
    bool handleKeyPress(int key);
    void handleKeyRelease(int key);

    void handleMousePress(QMouseEvent *evt);
    void handleMouseMove(QMouseEvent *evt);
    void handleMouseRelease(QMouseEvent *evt);

    // 推进一帧视角与物理移动。
    void stepMovement(Stage3D *stage, Camera *camera);

    // 立即把相机放到新的世界变换，并清零竖直速度与移动输入。
    void applyWorldTransform(Stage3D *stage, Camera *camera,
                             const Transform &world);
    void teleport(Stage3D *stage, Camera *camera, const Vec3 &pos,
                  const std::optional<Vec3> &lookAt = std::nullopt);

    // 穿门/翻窗平滑过场。
    bool inPortalTransition() const { return m_portalActive; }
    const PortalDef *usablePortal(const RoomManager *roomManager,
                                  const QString &currentRoom,
                                  const InteractTarget &target) const;
    bool startPortalTransition(RoomManager *roomManager, Camera *camera,
                               const QString &currentRoom, int targetIndex,
                               const PortalDef &portal);
    // 推进过场动画；若本帧刚结束，arrivedRoom 写入目标房间 id。
    bool stepPortalTransition(Camera *camera, QString *arrivedRoom = nullptr);

private:
    bool m_wasd[4] = {false, false, false, false};
    bool m_dragging = false;
    bool m_jumpQueued = false;
    bool m_falling = false;
    float m_ySpeed = 0.0f;
    QPoint m_lastMousePos;
    int m_xAcc = 0;
    int m_yAcc = 0;

    bool m_portalActive = false;
    qint64 m_portalStartMs = 0;
    qint64 m_portalDurationMs = 1400;
    QList<Vec3> m_portalPositions;
    QList<Vec3> m_portalLooks;
    QList<float> m_portalPrefix;
    float m_portalLength = 0.0f;
    QString m_portalDestRoom;
};

#endif // PLAYERCONTROLLER_H
