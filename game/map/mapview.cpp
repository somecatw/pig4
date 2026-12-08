#include "mapview.h"

#include "door.h"
#include "roommanager.h"
#include "stage3d.h"

#include <QFont>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPolygonF>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace {

QColor keyLockColor(const QString &lockId)
{
    if (lockId == QStringLiteral("key_1"))
        return QColor(0xff, 0x00, 0x00);
    if (lockId == QStringLiteral("key_2"))
        return QColor(0xff, 0xff, 0xff);
    if (lockId == QStringLiteral("key_4"))
        return QColor(0x00, 0xff, 0x00);
    if (lockId == QStringLiteral("key_6"))
        return QColor(0xff, 0x00, 0xff);
    if (lockId == QStringLiteral("key_7"))
        return QColor(0x99, 0x00, 0xff);
    if (lockId == QStringLiteral("key_8"))
        return QColor(0xff, 0x66, 0x00);
    if (lockId == QStringLiteral("key_9"))
        return QColor(0x00, 0x99, 0xff);
    if (lockId == QStringLiteral("silver_key"))
        return QColor(0xc0, 0xc0, 0xc0);
    return QColor(0x88, 0x88, 0x88);
}

bool numericKey(const QString &lockId, int *number)
{
    if (number == nullptr || !lockId.startsWith(QStringLiteral("key_")))
        return false;
    bool ok = false;
    const int value = lockId.mid(4).toInt(&ok);
    if (!ok || value <= 0)
        return false;
    *number = value;
    return true;
}

QColor contrastTextColor(const QColor &background)
{
    return qGray(background.rgb()) >= 128 ? QColor(Qt::black)
                                          : QColor(Qt::white);
}

void drawDoorSymbol(QPainter &painter, const QRectF &rect, const Door *door)
{
    painter.setBrush(Qt::NoBrush);
    if (door == nullptr || !door->isLocked()) {
        // 未锁定：白框 + 黑色正方形。
        painter.setPen(QPen(Qt::white, 1.3, Qt::SolidLine));
        painter.setBrush(Qt::black);
        painter.drawRect(rect);
        return;
    }

    if (door->lockType() == QStringLiteral("key")) {
        const QString lockId = door->lockId();
        const QColor fill = keyLockColor(lockId);
        painter.setPen(QPen(Qt::black, 1.3, Qt::SolidLine));
        painter.setBrush(fill);
        painter.drawRect(rect);

        int number = 0;
        if (numericKey(lockId, &number)) {
            QFont font = painter.font();
            font.setPixelSize(std::max(7, int(rect.height() * 0.72)));
            font.setBold(true);
            painter.setFont(font);
            painter.setPen(contrastTextColor(fill));
            painter.drawText(rect, Qt::AlignCenter, QString::number(number));
        }
        return;
    }

    // 非钥匙锁：黑框 + 0xffcc00，并从右上到左下画一条黑对角线。
    painter.setPen(QPen(Qt::black, 1.3, Qt::SolidLine));
    painter.setBrush(QColor(0xff, 0xcc, 0x00));
    painter.drawRect(rect);
    painter.setPen(QPen(Qt::black, 1.2, Qt::SolidLine));
    painter.drawLine(rect.topRight(), rect.bottomLeft());
}

} // namespace

class MapCanvas : public QWidget
{
public:
    MapCanvas(const MapDocument *document, Camera *camera, QWidget *parent)
        : QWidget(parent)
        , m_document(document)
        , m_camera(camera)
    {
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        setMinimumSize(400, 300);
    }

    void setFloor(int index)
    {
        m_floorIndex = index;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::black);
        if (m_document == nullptr || m_floorIndex < 0
            || m_floorIndex >= m_document->floors().size()) {
            return;
        }

        const MapFloor &floor = m_document->floors().at(m_floorIndex);
        const QRectF bounds = m_document->gridBounds();
        if (bounds.isNull())
            return;

        constexpr qreal margin = 42.0;
        const qreal sx = (width() - margin * 2.0) / std::max(0.1, bounds.width());
        const qreal sy = (height() - margin * 2.0) / std::max(0.1, bounds.height());
        const qreal scale = std::max(0.1, std::min(sx, sy));

        const QPointF center = bounds.center();
        // 地图整体顺时针旋转 90°：地图 y（北）朝屏幕右，地图 x 朝屏幕下。
        auto toScreen = [&](const QPointF &p) {
            return QPointF(width() * 0.5 + (p.y() - center.y()) * scale,
                           height() * 0.5 + (p.x() - center.x()) * scale);
        };
        auto mapRect = [&](const QRectF &r) {
            const QPointF a = toScreen(r.topLeft());
            const QPointF b = toScreen(r.bottomRight());
            return QRectF(QPointF(std::min(a.x(), b.x()), std::min(a.y(), b.y())),
                          QPointF(std::max(a.x(), b.x()), std::max(a.y(), b.y())));
        };

        // 绿色可行走区域。当前先用 cell/span 矩形；墙体壳来自 OBJ。
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 196, 0));
        for (const MapRoom &room : floor.rooms)
            painter.drawRect(mapRect(room.rect));

        // 黑色墙线。
        QPen wallPen(Qt::black);
        wallPen.setWidthF(2.0);
        painter.setPen(wallPen);
        for (const MapRoom &room : floor.rooms) {
            for (const QLineF &wall : room.walls)
                painter.drawLine(toScreen(wall.p1()), toScreen(wall.p2()));
        }

        // 门：未解锁白框黑块；钥匙锁用对应颜色并显示数字；
        // 非钥匙锁用黑框黄底和一条斜线。
        for (const MapDoor &mapDoor : floor.doors) {
            constexpr qreal size = 14.0 * 1.4;
            const QPointF p = toScreen(mapDoor.position);
            QRectF r(p.x() - size * 0.5, p.y() - size * 0.5, size, size);
            drawDoorSymbol(painter, r, mapDoor.door);
        }
        painter.setFont(QFont());

        // 楼梯照室内平面图的符号画：横向踏步 + 中线箭头 + 起点圆点。
        // 长边方向决定符号朝向；地图坐标到屏幕坐标还会做一次 90° 旋转。
        auto drawStair = [&](const QPointF &position,
                             const QPointF &mapDirection) {
            const QPointF p = toScreen(position);
            QPointF screenDirection(mapDirection.y(), mapDirection.x());
            if (std::hypot(screenDirection.x(), screenDirection.y()) < 1e-4)
                screenDirection = QPointF(0.0, -1.0);
            screenDirection /= std::hypot(screenDirection.x(),
                                          screenDirection.y());
            const qreal angle = std::atan2(screenDirection.x(),
                                           -screenDirection.y())
                              * 180.0 / 3.14159265358979323846;

            constexpr qreal halfWidth = 14.0;
            constexpr qreal halfHeight = 23.0;
            constexpr int treadCount = 9;
            painter.save();
            painter.translate(p);
            painter.rotate(angle);
            QRectF stairRect(-halfWidth, -halfHeight,
                             halfWidth * 2.0, halfHeight * 2.0);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(Qt::black, 1.15, Qt::SolidLine));
            for (int i = 0; i < treadCount; ++i) {
                const qreal y = stairRect.top()
                    + stairRect.height() * i / (treadCount - 1);
                painter.drawLine(QPointF(stairRect.left(), y),
                                 QPointF(stairRect.right(), y));
            }
            const QPointF centerTop(stairRect.center().x(), stairRect.top());
            const QPointF centerBottom(stairRect.center().x(),
                                       stairRect.bottom());
            painter.drawLine(centerTop, centerBottom);
            painter.drawLine(centerTop,
                             QPointF(centerTop.x() - 4.0, centerTop.y() + 7.0));
            painter.drawLine(centerTop,
                             QPointF(centerTop.x() + 4.0, centerTop.y() + 7.0));
            painter.setBrush(Qt::black);
            painter.setPen(Qt::NoPen);
            painter.drawEllipse(QPointF(centerBottom.x(),
                                        centerBottom.y() - 2.0), 2.0, 2.0);
            painter.restore();
        };

        for (const MapRoom &room : floor.rooms) {
            for (const MapStair &stair : room.stairs)
                drawStair(stair.position, stair.direction);
        }

        if (m_camera != nullptr
            && m_document->floorIndexForWorld(m_camera->camInfo.pos)
                   == m_floorIndex) {
            const QPointF point =
                m_document->playerMapPoint(m_camera->camInfo.pos);
            if (!point.isNull()) {
                const QPointF mapDirection = m_document->playerMapDirection(
                    m_camera->camInfo.pos, m_camera->camInfo.frame.axisZ);
                QPointF direction(mapDirection.y(), mapDirection.x());
                if (std::hypot(direction.x(), direction.y()) < 1e-4)
                    direction = QPointF(0, -1);
                direction /= std::hypot(direction.x(), direction.y());
                const QPointF side(-direction.y(), direction.x());
                constexpr qreal length = 17.0;
                constexpr qreal halfWidth = 7.0;
                const QPointF p = toScreen(point);
                QPolygonF arrow;
                arrow << p + direction * length
                      << p - direction * length * 0.5 + side * halfWidth
                      << p - direction * length * 0.5 - side * halfWidth;
                painter.setBrush(QColor(255, 0, 220));
                painter.setPen(QPen(Qt::black, 1.0));
                painter.drawPolygon(arrow);
            }
        }
    }

private:
    const MapDocument *m_document = nullptr;
    Camera *m_camera = nullptr;
    int m_floorIndex = 0;
};

MapView::MapView(RoomManager *roomManager, Camera *camera, QWidget *parent)
    : OverlayContent(parent)
    , m_roomManager(roomManager)
    , m_camera(camera)
{
    setObjectName(QStringLiteral("mapView"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        "QWidget#mapView { background: #050505; }"
        "QToolButton {"
        "  background: #181818; color: #eeeeee; border: 1px solid #404040;"
        "  border-radius: 6px; font-size: 18px;"
        "}"
        "QToolButton:hover { background: #303030; }"
        "QToolButton:disabled { color: #555555; }"
        "QLabel#mapFloor { color: #f0f0f0; font-size: 28px; font-weight: 600; }");

    m_document.build(m_roomManager);
    m_floorIndex = m_camera != nullptr
        ? m_document.floorIndexForWorld(m_camera->camInfo.pos) : -1;
    if (m_floorIndex < 0 && !m_document.floors().isEmpty())
        m_floorIndex = 0;

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 12, 18, 18);
    root->setSpacing(8);

    auto *top = new QHBoxLayout();
    top->addStretch(1);
    auto *closeButton = new QToolButton(this);
    closeButton->setText(QStringLiteral("✕"));
    closeButton->setFixedSize(42, 42);
    closeButton->setCursor(Qt::PointingHandCursor);
    connect(closeButton, &QToolButton::clicked,
            this, &OverlayContent::closeRequested);
    top->addWidget(closeButton, 0, Qt::AlignTop);
    root->addLayout(top);

    auto *body = new QHBoxLayout();
    body->setSpacing(12);
    m_canvas = new MapCanvas(&m_document, m_camera, this);
    body->addWidget(m_canvas, 1);
    if (m_roomManager != nullptr) {
        for (Door *door : m_roomManager->doors()) {
            if (door != nullptr) {
                connect(door, &Door::stateChanged, m_canvas,
                        QOverload<>::of(&QWidget::update));
            }
        }
    }

    auto *right = new QVBoxLayout();
    right->setSpacing(10);
    right->addStretch(1);
    m_upButton = new QToolButton(this);
    m_upButton->setText(QStringLiteral("▲"));
    m_upButton->setFixedSize(48, 48);
    m_upButton->setCursor(Qt::PointingHandCursor);
    connect(m_upButton, &QToolButton::clicked, this, [this] { changeFloor(1); });
    right->addWidget(m_upButton, 0, Qt::AlignHCenter);

    m_floorLabel = new QLabel(this);
    m_floorLabel->setObjectName(QStringLiteral("mapFloor"));
    m_floorLabel->setAlignment(Qt::AlignCenter);
    m_floorLabel->setFixedWidth(90);
    right->addWidget(m_floorLabel, 0, Qt::AlignHCenter);

    m_downButton = new QToolButton(this);
    m_downButton->setText(QStringLiteral("▼"));
    m_downButton->setFixedSize(48, 48);
    m_downButton->setCursor(Qt::PointingHandCursor);
    connect(m_downButton, &QToolButton::clicked, this, [this] { changeFloor(-1); });
    right->addWidget(m_downButton, 0, Qt::AlignHCenter);
    right->addStretch(1);
    body->addLayout(right, 0);

    root->addLayout(body, 1);
    m_canvas->setFloor(m_floorIndex);
    updateFloorControls();
}

bool MapView::handleContentKey(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_Escape) {
        emit closeRequested();
        return true;
    }
    if (evt->key() == Qt::Key_PageUp) {
        changeFloor(1);
        return true;
    }
    if (evt->key() == Qt::Key_PageDown) {
        changeFloor(-1);
        return true;
    }
    return OverlayContent::handleContentKey(evt);
}

void MapView::changeFloor(int delta)
{
    if (m_document.floors().isEmpty())
        return;
    const int lastFloor = int(m_document.floors().size()) - 1;
    m_floorIndex = std::clamp(m_floorIndex + delta, 0, lastFloor);
    if (m_canvas != nullptr)
        m_canvas->setFloor(m_floorIndex);
    updateFloorControls();
}

void MapView::updateFloorControls()
{
    if (m_document.floors().isEmpty()) {
        m_floorLabel->setText(QStringLiteral("--"));
        m_upButton->setEnabled(false);
        m_downButton->setEnabled(false);
        return;
    }
    m_floorLabel->setText(m_document.floors().at(m_floorIndex).label);
    m_upButton->setEnabled(m_floorIndex + 1 < m_document.floors().size());
    m_downButton->setEnabled(m_floorIndex > 0);
}
