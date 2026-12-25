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

    // 鼠标被捕获（光标隐藏并钉在屏幕中心）时，视角不再要求按住左键：
    // 每帧直接消费外部送入的移动增量。
    void setLookCaptured(bool on);
    void addLookDelta(int dx, int dy);
    void setMoveStick(QPointF axis) { m_moveStick = axis; }
    void queueJump() { m_jumpQueued = true; }
    // 鼠标视角倍率（1.0 为默认）。
    void setLookSensitivity(float sensitivity);
    float lookSensitivity() const { return m_lookSensitivity; }
    // 固定站位的场景交互也用普通行走时的转向和俯仰限制。
    void stepLook(Camera *camera);

    // 推进一帧视角与物理移动。frameScale = 本帧时长 / 原始 16ms 步长，
    // 让移动/重力与帧率无关；鼠标像素增量本身不缩放。
    void stepMovement(Stage3D *stage, Camera *camera, float frameScale = 1.0f);

    // 立即把相机放到新的世界变换，并清零竖直速度与移动输入。
    void applyWorldTransform(Stage3D *stage, Camera *camera,
                             const Transform &world);
    void teleport(Stage3D *stage, Camera *camera, const Vec3 &pos,
                  const std::optional<Vec3> &lookAt = std::nullopt);

    // 穿门/翻窗平滑过场。
    bool inPortalTransition() const { return m_portalActive; }
    // 外挂：Z 切换 noclip + 自由视角（无碰撞、无重力，WASD 沿相机朝向飞，
    // 空格上升、Shift 下降，俯仰不夹紧）。
    bool flyMode() const { return m_fly; }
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
    QPointF m_moveStick;
    bool m_dragging = false;
    bool m_lookCaptured = false;
    bool m_jumpQueued = false;
    bool m_falling = false;
    float m_ySpeed = 0.0f;
    QPoint m_lastMousePos;
    int m_xAcc = 0;
    int m_yAcc = 0;
    float m_lookSensitivity = 1.0f;

    bool m_fly = false;
    bool m_flyKeyHeld = false;
    bool m_spaceHeld = false;
    bool m_shiftHeld = false;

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
