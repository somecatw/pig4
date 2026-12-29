#include "widgetwindow.h"

#include <QCoreApplication>
#include <QDrag>
#include <QElapsedTimer>
#include <QGraphicsProxyWidget>
#include <QGraphicsSceneMouseEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QSurfaceFormat>
#include <QWidget>

WidgetWindow::WidgetWindow(QWidget &widget)
    : root(widget), scene(this), proxy(scene.addWidget(&root, Qt::FramelessWindowHint))
{
    // QPainter's GL engine uses the stencil buffer for paths and stroked
    // outlines. Without it, translucent joystick rings fill their bounds.
    auto surface = requestedFormat();
    surface.setStencilBufferSize(8);
    setFormat(surface);
    setFlag(Qt::FramelessWindowHint);
    setTitle(root.windowTitle());
    // A proxy redirects QWidget::update() to the scene, including child-only
    // invalidations. QOpenGLWindow coalesces them into one full redraw.
    connect(&scene, &QGraphicsScene::changed, this, [this](const QList<QRectF> &regions) {
        // Qt 6.8 also emits an empty list after the dirty region is flushed.
        if (!regions.isEmpty()) update();
    });
    scene.setFocusItem(proxy);
}

WidgetWindow::~WidgetWindow()
{
    proxy->setWidget(nullptr);
}

void WidgetWindow::resizeEvent(QResizeEvent *event)
{
    scene.setSceneRect(QRectF(QPointF(), event->size()));
    proxy->resize(event->size());
    QOpenGLWindow::resizeEvent(event);
}

void WidgetWindow::paintGL()
{
    QElapsedTimer timer;
    if (frameMeasured) timer.start();
    {
        QPainter painter(this);
        root.render(&painter);
        if (drag)
            painter.drawPixmap(lastPos - drag->hotSpot(), drag->pixmap());
    }
    if (frameMeasured)
        frameMeasured(timer.nsecsElapsed() / 1e6);
}

// The browser's native drop target would be the GL window, not the embedded
// widgets. Keep in-game copy drags in the scene, without a nested event loop.
bool WidgetWindow::startCopyDrag(QDrag *drag)
{
    auto *source = qobject_cast<QWidget *>(drag->source());
    auto *proxy = source ? source->window()->graphicsProxyWidget() : nullptr;
    auto *host = proxy && proxy->scene()
        ? dynamic_cast<WidgetWindow *>(proxy->scene()->parent()) : nullptr;
    if (!host) return false;
    if (host->drag) host->dragEvent(QEvent::GraphicsSceneDragLeave);
    host->drag = drag;
    host->dragEvent(QEvent::GraphicsSceneDragMove);
    return true;
}

void WidgetWindow::dragEvent(QEvent::Type type)
{
    QGraphicsSceneDragDropEvent event(type);
    event.setPos(lastPos);
    event.setScenePos(lastPos);
    event.setScreenPos(lastScreenPos);
    event.setSource(qobject_cast<QWidget *>(drag->source()));
    event.setMimeData(drag->mimeData());
    event.setPossibleActions(Qt::CopyAction);
    event.setProposedAction(Qt::CopyAction);
    event.setDropAction(Qt::CopyAction);
    if (type == QEvent::GraphicsSceneDragMove)
        event.setButtons(Qt::LeftButton);
    else {
        drag->deleteLater();
        drag.clear();
    }
    // The proxy handles hit testing, dragEnter/Leave and local coordinates.
    scene.sendEvent(proxy, &event);
    update();
}

void WidgetWindow::wheelEvent(QWheelEvent *wheel)
{
    QGraphicsSceneWheelEvent event(QEvent::GraphicsSceneWheel);
    event.setScenePos(wheel->position());
    event.setScreenPos(wheel->globalPosition().toPoint());
    event.setButtons(wheel->buttons());
    event.setModifiers(wheel->modifiers());
    event.setPixelDelta(wheel->pixelDelta());
    event.setPhase(wheel->phase());
    event.setInverted(wheel->inverted());
    const auto delta = wheel->angleDelta();
    event.setOrientation(delta.y() ? Qt::Vertical : Qt::Horizontal);
    event.setDelta(delta.y() ? delta.y() : delta.x());
    QCoreApplication::sendEvent(&scene, &event);
    wheel->setAccepted(event.isAccepted());
}

void WidgetWindow::forwardMouse(QMouseEvent *mouse, QEvent::Type type)
{
    QGraphicsSceneMouseEvent event(type);
    event.setScenePos(mouse->position());
    event.setScreenPos(mouse->globalPosition().toPoint());
    event.setLastScenePos(lastPos);
    event.setLastScreenPos(lastScreenPos);
    event.setButton(mouse->button());
    event.setButtons(mouse->buttons());
    event.setModifiers(mouse->modifiers());
    event.setTimestamp(mouse->timestamp());
    event.setSource(mouse->source());
    lastPos = event.scenePos();
    lastScreenPos = event.screenPos();
    if (drag && type == QEvent::GraphicsSceneMouseMove) {
        dragEvent(QEvent::GraphicsSceneDragMove);
        mouse->accept();
        return;
    }
    if (drag && type == QEvent::GraphicsSceneMouseRelease && mouse->button() == Qt::LeftButton) {
        dragEvent(QEvent::GraphicsSceneDragMove);
        if (drag) dragEvent(QEvent::GraphicsSceneDrop);
        // Also release the scene's original mouse grab.
    }
    QCoreApplication::sendEvent(&scene, &event);
    mouse->setAccepted(event.isAccepted());
}

bool WidgetWindow::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseMove:
        forwardMouse(static_cast<QMouseEvent *>(event), QEvent::GraphicsSceneMouseMove);
        return true;
    case QEvent::MouseButtonPress:
        forwardMouse(static_cast<QMouseEvent *>(event), QEvent::GraphicsSceneMousePress);
        return true;
    case QEvent::MouseButtonRelease:
        forwardMouse(static_cast<QMouseEvent *>(event), QEvent::GraphicsSceneMouseRelease);
        return true;
    case QEvent::MouseButtonDblClick:
        forwardMouse(static_cast<QMouseEvent *>(event), QEvent::GraphicsSceneMouseDoubleClick);
        return true;
    case QEvent::KeyPress:
        if (drag && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
            dragEvent(QEvent::GraphicsSceneDragLeave);
            return true;
        }
        [[fallthrough]];
    case QEvent::KeyRelease:
        return QCoreApplication::sendEvent(&scene, event);
    case QEvent::FocusIn:
    case QEvent::FocusOut:
    case QEvent::WindowActivate:
    case QEvent::WindowDeactivate:
        if (drag && (event->type() == QEvent::FocusOut || event->type() == QEvent::WindowDeactivate))
            dragEvent(QEvent::GraphicsSceneDragLeave);
        QCoreApplication::sendEvent(&scene, event);
        break;
    default:
        break;
    }
    return QOpenGLWindow::event(event);
}
