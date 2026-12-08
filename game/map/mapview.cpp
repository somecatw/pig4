#include "mapview.h"

#include "door.h"
#include "maprender.h"
#include "mapstate.h"
#include "roommanager.h"
#include "stage3d.h"

#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QSizeF>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

class MapCanvas : public QWidget
{
public:
    struct HoverInfo
    {
        enum Kind { None, Room, Door };
        Kind kind = None;
        QString text;
        QColor color = Qt::white;
    };

    MapCanvas(const MapDocument *document, Camera *camera, QWidget *parent)
        : QWidget(parent)
        , m_document(document)
        , m_camera(camera)
    {
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        setMouseTracking(true);
        setMinimumSize(400, 300);
    }

    void setFloor(int index)
    {
        m_floorIndex = index;
        m_hover = {};
        if (m_mouseInside)
            updateHover();
        else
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
        const QRectF grid = m_document->gridBounds();
        if (grid.isNull())
            return;

        // 缩放和平移都固定按全楼 3×3 范围计算，保证各层一致。
        const MapProjection proj = projection();
        drawMapFloor(painter, floor, proj);
        drawMapPlayer(painter, *m_document, m_camera, m_floorIndex, proj);

        if (m_hover.kind != HoverInfo::None)
            drawTooltip(painter);
    }

    void mouseMoveEvent(QMouseEvent *evt) override
    {
        m_mousePos = evt->pos();
        m_mouseInside = true;
        updateHover();
    }

    void leaveEvent(QEvent *evt) override
    {
        QWidget::leaveEvent(evt);
        m_mouseInside = false;
        m_hover = {};
        update();
    }

private:
    MapProjection projection() const
    {
        MapProjection proj;
        const QRectF grid = m_document->gridBounds();
        proj.center = grid.center();
        proj.viewport = QSizeF(width(), height());
        constexpr qreal margin = 42.0;
        const qreal sx = (width() - margin * 2.0)
                       / std::max(0.1, grid.width());
        const qreal sy = (height() - margin * 2.0)
                       / std::max(0.1, grid.height());
        proj.scale = std::max(0.1, std::min(sx, sy));
        return proj;
    }

    void updateHover()
    {
        m_hover = {};
        if (!m_mouseInside || m_document == nullptr || m_floorIndex < 0
            || m_floorIndex >= m_document->floors().size()) {
            update();
            return;
        }

        const MapFloor &floor = m_document->floors().at(m_floorIndex);
        const MapProjection proj = projection();
        const QPointF mouse(m_mousePos);

        // 门优先：图标比较大，留一个比图标稍大的命中半径。
        for (const MapDoor &mapDoor : floor.doors) {
            const Door *door = mapDoor.door;
            if (door == nullptr)
                continue;
            const QPointF delta = proj.toScreen(mapDoor.position) - mouse;
            if (delta.x() * delta.x() + delta.y() * delta.y()
                > 14.0 * 14.0) {
                continue;
            }
            if (!door->isLocked()) {
                m_hover = {HoverInfo::Door,
                           QStringLiteral("门锁状态：未上锁"),
                           QColor(0x38, 0xc8, 0x38)};
            } else if (door->lockType() == QStringLiteral("key")) {
                m_hover = {HoverInfo::Door,
                           QStringLiteral("门锁状态：锁定\n解锁钥匙：")
                               + door->lockDisplayName(),
                           QColor(0x8b, 0x00, 0x8b)};
            } else {
                m_hover = {HoverInfo::Door,
                           QStringLiteral("门锁状态：锁定\n解锁钥匙：未知"),
                           QColor(0xad, 0x00, 0xad)};
            }
            update();
            return;
        }

        for (int i = int(floor.rooms.size()) - 1; i >= 0; --i) {
            const MapRoom &room = floor.rooms.at(i);
            if (!proj.toScreen(room.rect).contains(mouse))
                continue;
            m_hover = {HoverInfo::Room, room.name, Qt::white};
            update();
            return;
        }
        update();
    }

    void drawTooltip(QPainter &painter)
    {
        QFont font = painter.font();
        font.setPixelSize(14);
        painter.setFont(font);
        const QFontMetrics fm(font);
        constexpr int padX = 8;
        constexpr int padY = 6;
        const QRect textBounds = fm.boundingRect(
            QRect(0, 0, 420, 200), Qt::TextWordWrap, m_hover.text);
        const QSize boxSize(textBounds.width() + padX * 2,
                            textBounds.height() + padY * 2);
        QPoint pos = m_mousePos + QPoint(16, 16);
        if (pos.x() + boxSize.width() > width() - 8)
            pos.setX(m_mousePos.x() - 16 - boxSize.width());
        if (pos.y() + boxSize.height() > height() - 8)
            pos.setY(m_mousePos.y() - 16 - boxSize.height());
        pos.setX(std::clamp(pos.x(), 8,
                            std::max(8, width() - boxSize.width() - 8)));
        pos.setY(std::clamp(pos.y(), 8,
                            std::max(8, height() - boxSize.height() - 8)));

        const QRect box(pos, boxSize);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::black);
        painter.drawRect(box);
        painter.setPen(QPen(QColor(80, 80, 80), 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(box.adjusted(0, 0, -1, -1));
        painter.setPen(m_hover.color);
        painter.drawText(box.adjusted(padX, padY, -padX, -padY),
                         Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
                         m_hover.text);
    }

    const MapDocument *m_document = nullptr;
    Camera *m_camera = nullptr;
    int m_floorIndex = 0;
    QPoint m_mousePos;
    bool m_mouseInside = false;
    HoverInfo m_hover;
};

MapView::MapView(RoomManager *roomManager, Camera *camera,
                 const MapState *state, QWidget *parent)
    : OverlayContent(parent)
    , m_roomManager(roomManager)
    , m_camera(camera)
    , m_state(state)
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

    m_document.build(m_roomManager, state);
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

    if (m_state != nullptr) {
        connect(m_state, &MapState::stateChanged,
                this, &MapView::rebuildMap);
    }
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

void MapView::rebuildMap()
{
    m_document.build(m_roomManager, m_state);
    const int lastFloor = int(m_document.floors().size()) - 1;
    m_floorIndex = lastFloor >= 0
        ? std::clamp(m_floorIndex, 0, lastFloor) : -1;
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
    m_floorIndex = std::clamp(m_floorIndex, 0,
                              int(m_document.floors().size()) - 1);
    m_floorLabel->setText(m_document.floors().at(m_floorIndex).label);
    m_upButton->setEnabled(m_floorIndex + 1 < m_document.floors().size());
    m_downButton->setEnabled(m_floorIndex > 0);
}
