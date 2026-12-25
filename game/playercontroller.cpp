#include "playercontroller.h"

#include "buildingmanifest.h"
#include "door.h"
#include "room.h"
#include "roommanager.h"
#include "stage3d.h"

#include <QDateTime>
#include <QDebug>
#include <QMouseEvent>
#include <algorithm>
#include <cmath>
#include <set>

namespace {

constexpr float kMoveSpeed = 40.0f;
constexpr float kFlySpeed = 120.0f;
constexpr float kLiftThreshold = 162.0f;
constexpr float kHeadClearance = 100.0f;

BBox3D charaBox(const Vec3 &pos, bool extraY = false)
{
    BBox3D box;
    box.x1 = pos.x - 100.0f;
    box.x2 = pos.x + 100.0f;
    box.y1 = pos.y - 5.0f;
    box.y2 = pos.y + PlayerController::EyeHeight + (extraY ? 50.0f : 0.0f);
    box.z1 = pos.z - 100.0f;
    box.z2 = pos.z + 100.0f;
    return box;
}

Vec3 slideMove(Stage3D *stage, const Vec3 &pos, Vec3 mov)
{
    // 头顶短盒做得比身体窄，只拦截真正压在头上的东西，不参与贴墙滑动。
    constexpr float headHalfWidth = 50.0f;
    auto headBlocked = [stage, headHalfWidth](const Vec3 &p) {
        BBox3D head;
        head.x1 = p.x - headHalfWidth;
        head.x2 = p.x + headHalfWidth;
        head.y1 = p.y - kHeadClearance;
        head.y2 = p.y - 5.0f;
        head.z1 = p.z - headHalfWidth;
        head.z2 = p.z + headHalfWidth;
        return !stage->boxtest(head).empty();
    };
    if (!headBlocked(pos) && headBlocked(pos + mov))
        return {0.0f, 0.0f, 0.0f};

    Vec3 unit = mov.normalized();
    const std::set<BoxtestResult> hit = stage->boxtest(
        charaBox(pos + mov + Vec3{0.0f, -kLiftThreshold, 0.0f}, false));
    for (const auto &r : hit) {
        if (r.normal.dot({0.0f, -1.0f, 0.0f}) < 0.7f
            && r.normal.dot(unit) <= 0.0f) {
            const Vec3 tangent = r.normal.cross({0.0f, 1.0f, 0.0f}).normalized();
            mov = tangent * mov.dot(tangent);
            unit = mov.normalized();
        }
    }
    return mov;
}

} // namespace

Transform lookAtTransform(const Vec3 &pos, const Vec3 &target)
{
    Vec3 axisZ = (target - pos).normalized();
    const Vec3 up = {0.0f, -1.0f, 0.0f};
    Vec3 axisX = axisZ.cross(up);
    if (axisX.len() < 1e-5f)
        axisX = {1.0f, 0.0f, 0.0f};
    axisX.normalize();
    const Vec3 axisY = axisZ.cross(axisX).normalized();
    return {pos, Mat3(axisX, axisY, axisZ)};
}

void PlayerController::resetInput()
{
    m_moveStick = {};
    m_wasd[0] = m_wasd[1] = m_wasd[2] = m_wasd[3] = false;
    m_dragging = false;
    m_jumpQueued = false;
    m_spaceHeld = false;
    m_shiftHeld = false;
    m_flyKeyHeld = false;
    m_xAcc = 0;
    m_yAcc = 0;
}

void PlayerController::stopMotion()
{
    resetInput();
    m_falling = false;
    m_ySpeed = 0.0f;
}

bool PlayerController::handleKeyPress(int key)
{
    switch (key) {
    case Qt::Key_W: m_wasd[0] = true; return true;
    case Qt::Key_A: m_wasd[1] = true; return true;
    case Qt::Key_S: m_wasd[2] = true; return true;
    case Qt::Key_D: m_wasd[3] = true; return true;
    case Qt::Key_Space: queueJump(); m_spaceHeld = true; return true;
    case Qt::Key_Shift: m_shiftHeld = true; return true;
#ifndef PIG4_DISABLE_CHEATS
    case Qt::Key_Z:
        // 按住不放时系统会自动重复，按下沿才切换。
        if (!m_flyKeyHeld) {
            m_flyKeyHeld = true;
            m_fly = !m_fly;
            m_falling = false;
            m_ySpeed = 0.0f;
            m_jumpQueued = false;
            qDebug() << "fly mode" << (m_fly ? "on" : "off");
        }
        return true;
#endif
    default: return false;
    }
}

void PlayerController::handleKeyRelease(int key)
{
    switch (key) {
    case Qt::Key_W: m_wasd[0] = false; break;
    case Qt::Key_A: m_wasd[1] = false; break;
    case Qt::Key_S: m_wasd[2] = false; break;
    case Qt::Key_D: m_wasd[3] = false; break;
    case Qt::Key_Space: m_spaceHeld = false; break;
    case Qt::Key_Shift: m_shiftHeld = false; break;
#ifndef PIG4_DISABLE_CHEATS
    case Qt::Key_Z: m_flyKeyHeld = false; break;
#endif
    default: break;
    }
}

void PlayerController::handleMousePress(QMouseEvent *evt)
{
    if (evt->button() == Qt::LeftButton) {
        m_dragging = true;
        m_lastMousePos = evt->pos();
    }
}

void PlayerController::handleMouseMove(QMouseEvent *evt)
{
    if (!m_dragging)
        return;
    const QPoint cur = evt->pos();
    m_xAcc += cur.x() - m_lastMousePos.x();
    m_yAcc += cur.y() - m_lastMousePos.y();
    m_lastMousePos = cur;
}

void PlayerController::handleMouseRelease(QMouseEvent *evt)
{
    if (evt->button() == Qt::LeftButton)
        m_dragging = false;
}

void PlayerController::setLookCaptured(bool on)
{
    m_lookCaptured = on;
    m_dragging = false;
    m_xAcc = 0;
    m_yAcc = 0;
}

void PlayerController::addLookDelta(int dx, int dy)
{
    m_xAcc += dx;
    m_yAcc += dy;
}

void PlayerController::setLookSensitivity(float sensitivity)
{
    m_lookSensitivity = qBound(0.2f, sensitivity, 3.0f);
}

void PlayerController::stepLook(Camera *camera)
{
    const float lookStep = 0.01f * m_lookSensitivity;
    // Touch can end between ticks. Consume the last delta even after release.
    if (m_xAcc || m_yAcc) {
        camera->rotateAroundAxis({0.0f, 1.0f, 0.0f}, -lookStep * m_xAcc);
        // 俯仰小步旋转、逐步检查：整段一次转的话，大甩动可能转过 90°，
        // 又在 270° 之后回到“看起来正常”的朝向，末态检查就漏过去了。
        float pitchLeft = lookStep * m_yAcc;
        constexpr float kPitchStep = 0.02f;   // 每步约 1.1°
        while (std::fabs(pitchLeft) > 1e-6f) {
            const float step = std::clamp(pitchLeft, -kPitchStep, kPitchStep);
            const Transform prev = camera->getTransform();
            camera->rotateAroundAxis(camera->getTransform().rotation.row(0),
                                     step);
            if (camera->getGlobalTransform().rotation.row(1).y <= 0.0f) {
                camera->setTransform(prev);
                break;
            }
            pitchLeft -= step;
        }
        m_xAcc = 0;
        m_yAcc = 0;
    }
}

void PlayerController::stepMovement(Stage3D *stage, Camera *camera,
                                    float frameScale)
{
    if (stage == nullptr || camera == nullptr)
        return;

    const float scale = qBound(0.0f, frameScale, 8.0f);
    if (m_fly) {
        if (m_dragging || m_lookCaptured) {
            const float lookStep = 0.01f * m_lookSensitivity;
            camera->rotateAroundAxis({0.0f, 1.0f, 0.0f}, -lookStep * m_xAcc);
            camera->rotateAroundAxis(camera->getTransform().rotation.row(0),
                                     lookStep * m_yAcc);
            m_xAcc = 0;
            m_yAcc = 0;
        }

        const Vec3 forward = camera->camInfo.frame.axisZ;
        const Vec3 right = camera->camInfo.frame.axisX;
        const Vec3 down = {0.0f, 1.0f, 0.0f};
        Vec3 mov = {0.0f, 0.0f, 0.0f};
        if (m_wasd[0]) mov += forward;
        if (m_wasd[1]) mov -= right;
        if (m_wasd[2]) mov -= forward;
        if (m_wasd[3]) mov += right;
        if (m_spaceHeld) mov -= down;
        if (m_shiftHeld) mov += down;
        if (mov.len() > 1e-5f) {
            camera->moveToLocalPos(camera->camInfo.pos
                                   + mov.normalized() * (kFlySpeed * scale));
        }
        m_jumpQueued = false;
        return;
    }

    stepLook(camera);

    const Vec3 vz = camera->camInfo.frame.axisZ;
    const Vec3 up = {0.0f, 1.0f, 0.0f};
    const Vec3 front = (vz - up * up.dot(vz)).normalized();
    const Vec3 left = front.cross(up);

    Vec3 mov = {0.0f, 0.0f, 0.0f};
    Vec3 pos = camera->camInfo.pos;
    if (m_wasd[0]) mov += front;
    if (m_wasd[1]) mov += left;
    if (m_wasd[2]) mov -= front;
    if (m_wasd[3]) mov -= left;
    if (!m_moveStick.isNull())
        mov -= front * float(m_moveStick.y()) + left * float(m_moveStick.x());

    const float speed = mov.len();
    if (speed > 1e-5f) {
        mov = mov * (kMoveSpeed * scale / std::max(1.0f, speed));
        mov = slideMove(stage, pos, mov);
        const std::set<BoxtestResult> res = stage->boxtest(
            charaBox(pos + mov + Vec3{0.0f, -kLiftThreshold, 0.0f}));
        bool wallBlocked = false;
        for (const auto &r : res) {
            if (std::abs(r.normal.dot({0.0f, -1.0f, 0.0f})) < 0.7f
                && r.normal.dot(mov.normalized()) < -0.01f) {
                wallBlocked = true;
                break;
            }
        }
        if (wallBlocked)
            mov *= 0.0f;
        pos += mov;
    }

    if (m_jumpQueued && !m_falling) {
        m_falling = true;
        m_jumpQueued = false;
        m_ySpeed = -40.0f;
    }

    const auto boxRes = stage->boxtest(charaBox(pos, true));
    float groundYMin = 1e9f;
    bool groundHit = false;
    const float feetY = pos.y + EyeHeight;
    for (const auto &r : boxRes) {
        if (r.normal.dot({0.0f, -1.0f, 0.0f}) > 0.7f
            && r.ymin >= feetY - 200.0f) {
            groundYMin = std::min(groundYMin, r.ymin);
            groundHit = true;
        }
    }

    const SceneRayHit upHit = stage->raytest({pos, {0.0f, -1.0f, 0.0f}});
    if (m_ySpeed < 0.0f && !upHit.miss() && upHit.dis < kHeadClearance) {
        m_ySpeed = 0.0f;
    } else if (m_ySpeed >= 0.0f && groundHit) {
        const float targetEyeY = groundYMin - EyeHeight;
        const float rise = pos.y - targetEyeY;
        const bool overheadBlocked = rise > 1.0f && !upHit.miss()
            && upHit.dis - rise < kHeadClearance;
        m_ySpeed = 0.0f;
        m_falling = false;
        if (overheadBlocked)
            camera->moveToLocalPos({pos.x, pos.y, pos.z});
        else
            camera->moveToLocalPos({pos.x, targetEyeY, pos.z});
    } else {
        m_falling = true;
        m_ySpeed += 2.0f * scale;
        camera->translate(mov);
        camera->translate({0.0f, m_ySpeed * scale, 0.0f});
    }
}

void PlayerController::applyWorldTransform(Stage3D *stage, Camera *camera,
                                           const Transform &world)
{
    if (stage == nullptr || camera == nullptr)
        return;
    const Transform rootGlobal = stage->root->getGlobalTransform();
    camera->setTransform(world * rootGlobal.inverseTransform());
    camera->updatePosition(world);
    stopMotion();
}

void PlayerController::teleport(Stage3D *stage, Camera *camera, const Vec3 &pos,
                                const std::optional<Vec3> &lookAt)
{
    if (stage == nullptr || camera == nullptr)
        return;
    Transform world = camera->getGlobalTransform();
    if (lookAt.has_value())
        world = lookAtTransform(pos, *lookAt);
    else
        world.translation = pos;
    applyWorldTransform(stage, camera, world);
}

const PortalDef *PlayerController::usablePortal(
    const RoomManager *roomManager, const QString &currentRoom,
    const InteractTarget &target) const
{
    if (roomManager == nullptr)
        return nullptr;
    const PortalDef *portal = roomManager->portalFor(target.room, target.id);
    if (portal == nullptr)
        return nullptr;

    if (currentRoom == portal->fromRoom)
        return portal->hasEnd(portal->toRoom) ? portal : nullptr;
    if (currentRoom == portal->toRoom)
        return portal->hasEnd(portal->fromRoom) ? portal : nullptr;
    return nullptr;
}

bool PlayerController::startPortalTransition(RoomManager *roomManager,
                                             Camera *camera,
                                             const QString &currentRoom,
                                             int targetIndex,
                                             const PortalDef &portal)
{
    if (roomManager == nullptr || camera == nullptr)
        return false;

    QString toRoom;
    if (currentRoom == portal.fromRoom)
        toRoom = portal.toRoom;
    else if (currentRoom == portal.toRoom)
        toRoom = portal.fromRoom;
    else {
        qWarning() << "portal cannot be used from room:" << currentRoom;
        return false;
    }

    Room *to = roomManager->room(toRoom);
    if (to == nullptr || !portal.hasEnd(toRoom)) {
        qWarning() << "portal destination/end missing:" << portal.id << toRoom;
        return false;
    }

    const PortalEnd &dest = portal.ends.value(toRoom);
    const Vec3 endPos = roomManager->roomSourceToWorld(
        to, {dest.pos[0], dest.pos[1], dest.pos[2]});
    const Vec3 endLook = roomManager->roomSourceToWorld(
        to, {dest.lookAt[0], dest.lookAt[1], dest.lookAt[2]});

    m_portalPositions.clear();
    m_portalLooks.clear();
    const Vec3 startPos = camera->camInfo.pos;
    const Vec3 startLook = startPos + camera->camInfo.frame.axisZ * 400.0f;
    m_portalPositions.append(startPos);
    m_portalLooks.append(startLook);

    bool hasOpening = false;
    Vec3 opening;
    if (targetIndex >= 0 && targetIndex < roomManager->interactables().size()) {
        Door *door = roomManager->interactables()[targetIndex].door;
        if (door != nullptr && door->hasColliderVolume()) {
            opening = door->colliderTransform().translation;
            hasOpening = true;
        }
    }

    const Vec3 midLook = startLook + (endLook - startLook) * 0.5f;
    if (hasOpening
        && (opening - m_portalPositions.last()).len() > 1.0f
        && (endPos - opening).len() > 1.0f) {
        m_portalPositions.append(opening);
        m_portalLooks.append(midLook);
    }

    if ((endPos - m_portalPositions.last()).len() > 1.0f) {
        m_portalPositions.append(endPos);
        m_portalLooks.append(endLook);
    } else {
        m_portalPositions.last() = endPos;
        m_portalLooks.last() = endLook;
    }

    m_portalPrefix.clear();
    m_portalLength = 0.0f;
    m_portalPrefix.append(0.0f);
    for (int i = 1; i < m_portalPositions.size(); ++i) {
        m_portalLength += (m_portalPositions[i] - m_portalPositions[i - 1]).len();
        m_portalPrefix.append(m_portalLength);
    }

    m_portalActive = true;
    m_portalStartMs = QDateTime::currentMSecsSinceEpoch();
    m_portalDestRoom = toRoom;
    stopMotion();

    qDebug() << "portal transition:" << portal.id
             << currentRoom << "->" << toRoom
             << "path points" << m_portalPositions.size()
             << "length" << m_portalLength;
    return true;
}

bool PlayerController::stepPortalTransition(Camera *camera, QString *arrivedRoom)
{
    if (!m_portalActive || camera == nullptr)
        return false;

    const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - m_portalStartMs;
    float t = m_portalDurationMs > 0
        ? float(elapsed) / float(m_portalDurationMs) : 1.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    const float e = t * t * (3.0f - 2.0f * t);

    Vec3 pos = m_portalPositions.last();
    Vec3 look = m_portalLooks.last();

    if (m_portalLength > 1e-4f && m_portalPositions.size() >= 2) {
        const float distance = e * m_portalLength;
        int segment = 0;
        while (segment + 2 < m_portalPositions.size()
               && distance > m_portalPrefix[segment + 1]) {
            ++segment;
        }
        const float segStart = m_portalPrefix[segment];
        const float segLen = m_portalPrefix[segment + 1] - segStart;
        const float u = segLen > 1e-5f
            ? std::clamp((distance - segStart) / segLen, 0.0f, 1.0f) : 0.0f;
        const Vec3 &p0 = m_portalPositions[segment];
        const Vec3 &p1 = m_portalPositions[segment + 1];
        pos = p0 + (p1 - p0) * u;
        const Vec3 &l0 = m_portalLooks[segment];
        const Vec3 &l1 = m_portalLooks[segment + 1];
        look = l0 + (l1 - l0) * u;
    }

    if (t >= 1.0f) {
        pos = m_portalPositions.last();
        look = m_portalLooks.last();
        m_portalActive = false;
        if (arrivedRoom != nullptr)
            *arrivedRoom = m_portalDestRoom;
        qDebug() << "portal transition finished, room:" << m_portalDestRoom;
    }

    camera->setTransform(lookAtTransform(pos, look));
    return m_portalActive;
}
