#pragma once

#include <QGraphicsScene>
#include <QOpenGLWindow>
#include <QPointer>
#include <functional>

class QDrag;

// The caller owns the widget tree. No QGraphicsView or second visible window.
class WidgetWindow final : public QOpenGLWindow {
public:
    explicit WidgetWindow(QWidget &root);
    ~WidgetWindow() override;
    static bool startCopyDrag(QDrag *drag);
    std::function<void(double)> frameMeasured;

private:
    void paintGL() override;
    void resizeEvent(QResizeEvent *) override;
    bool event(QEvent *) override;
    void forwardMouse(QMouseEvent *, QEvent::Type);
    void wheelEvent(QWheelEvent *) override;
    void dragEvent(QEvent::Type type);

    QWidget &root;
    QGraphicsScene scene;
    QGraphicsProxyWidget *proxy;
    QPointF lastPos;
    QPoint lastScreenPos;
    QPointer<QDrag> drag;
};
