#include "minimapwidget.h"

#include "door.h"
#include "maprender.h"
#include "mapstate.h"
#include "roommanager.h"
#include "stage3d.h"

#include <QPainter>
#include <cmath>

namespace {

bool vec3Differs(const Vec3 &a, const Vec3 &b, float eps = 1e-3f)
{
    return std::fabs(a.x - b.x) > eps
        || std::fabs(a.y - b.y) > eps
        || std::fabs(a.z - b.z) > eps;
}

} // namespace

MiniMapWidget::MiniMapWidget(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setFocusPolicy(Qt::NoFocus);
}

void MiniMapWidget::bind(RoomManager *roomManager,
                         Camera *camera,
                         const MapState *state)
{
    if (m_state != nullptr)
        disconnect(m_state, nullptr, this, nullptr);
    if (m_roomManager != nullptr) {
        for (Door *door : m_roomManager->doors()) {
            if (door != nullptr)
                disconnect(door, nullptr, this, nullptr);
        }
    }

    m_roomManager = roomManager;
    m_camera = camera;
    m_state = state;
    m_hasLastCamera = false;
    m_lastFloorIndex = -1;

    if (m_state != nullptr) {
        connect(m_state, &MapState::stateChanged,
                this, &MiniMapWidget::rebuild);
    }
    if (m_roomManager != nullptr) {
        for (Door *door : m_roomManager->doors()) {
            if (door != nullptr) {
                connect(door, &Door::stateChanged,
                        this, QOverload<>::of(&QWidget::update));
            }
        }
    }

    rebuild();
}

void MiniMapWidget::rebuild()
{
    m_document.build(m_roomManager, m_state);
    m_lastRotated = m_roomManager != nullptr && m_roomManager->floorsRotated();
    m_hasLastCamera = false;
    update();
}

void MiniMapWidget::refresh()
{
    if (m_camera == nullptr || !isVisible())
        return;

    // 转动魔方之后楼层平面图要跟着重画。
    const bool rotated = m_roomManager != nullptr
        && m_roomManager->floorsRotated();
    if (rotated != m_lastRotated) {
        rebuild();
        return;
    }

    const Vec3 pos = m_camera->camInfo.pos;
    const Vec3 dir = m_camera->camInfo.frame.axisZ;
    const int floorIndex = m_document.floorIndexForWorld(pos);

    if (!m_hasLastCamera
        || floorIndex != m_lastFloorIndex
        || vec3Differs(pos, m_lastPos, 1e-2f)
        || vec3Differs(dir, m_lastDir, 1e-3f)) {
        m_hasLastCamera = true;
        m_lastPos = pos;
        m_lastDir = dir;
        m_lastFloorIndex = floorIndex;
        update();
    }
}

void MiniMapWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor(0x0b, 0x0b, 0x0e));
    if (m_camera == nullptr || m_roomManager == nullptr)
        return;

    const int floorIndex = m_document.floorIndexForWorld(m_camera->camInfo.pos);
    if (floorIndex < 0 || floorIndex >= m_document.floors().size())
        return;

    const QPointF playerPoint = m_document.playerMapPoint(m_camera->camInfo.pos);
    if (playerPoint.isNull())
        return;

    MapProjection proj;
    proj.scale = kFixedScale;
    proj.center = playerPoint;
    proj.viewport = QSizeF(width(), height());

    MapRenderStyle style;
    style.wallWidth = 1.5;
    style.doorSize = 11.0;
    style.doorPenWidth = 1.0;
    style.stairScale = 0.55;
    style.playerLength = 9.0;
    style.playerHalfWidth = 4.5;

    painter.setClipRect(rect());
    painter.setRenderHint(QPainter::Antialiasing, true);
    drawMapFloor(painter, m_document.floors().at(floorIndex), proj, style);
    drawMapPlayer(painter, m_document, m_camera, floorIndex, proj, style);
}
