#include "touchcontrols.h"
#include "gameui.h"
#include "playercontroller.h"
#include "stage3d.h"

#include <QPainter>
#include <QTouchEvent>
#include <cmath>

namespace {
struct Layout {
    explicit Layout(QSize size)
        : scale(qBound(0.65, size.height() / 660., 1.25)),
          base(135 * scale, size.height() - 135 * scale),
          jump(size.width() - 100 * scale, size.height() - 225 * scale),
          action(size.width() - 136 * scale, size.height() - 105 * scale) {}

    qreal scale;
    QPointF base, jump, action;
    qreal radius = 80 * scale;
    qreal jumpRadius = 42 * scale;
    qreal actionRadius = 54 * scale;
};

qreal length(QPointF p) { return std::hypot(p.x(), p.y()); }
}

TouchControls::TouchControls(Stage3D *s, PlayerController &p, DialogueBar *d)
    : QWidget(s), stage(s), player(p), dialogue(d)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setGeometry(s->rect());
}

void TouchControls::releaseContacts()
{
    stickId = lookId = jumpId = actionId = -1;
    stick = {};
    player.setMoveStick({});
}

void TouchControls::cancel()
{
    releaseContacts();
    player.resetInput();
}

bool TouchControls::handleWindowEvent(QEvent *e)
{
    switch (e->type()) {
    case QEvent::TouchCancel:
        if (!ownsGesture)
            return false;
        ownsGesture = false;
        cancel();
        e->accept();
        return true;
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
        break;
    default:
        return false;
    }
    auto *touch = static_cast<QTouchEvent *>(e);
    const QPointF origin = mapTo(window(), QPointF());
    const QRectF area(QPointF(), size());
    if (e->type() == QEvent::TouchBegin) {
        releaseContacts();
        // Leave gestures starting in a menu, the sidebar or the toolbar to Qt.
        ownsGesture = isVisible() && !player.inPortalTransition() && touch->pointCount()
            && area.contains(touch->point(0).position() - origin);
    }
    if (!ownsGesture)
        return false;
    if (e->type() == QEvent::TouchEnd)
        ownsGesture = false;
    // Consume through the final release, even if interaction opened a puzzle.
    e->accept();
    if (!isVisible() || player.inPortalTransition()) {
        releaseContacts();
        return true;
    }

    const Layout ui(size());
    using State = QEventPoint::State;
    // Use the full window snapshot, including stationary fingers.
    // Reconcile old owners before handling any presses: IDs can be reused, and
    // a replacement press can precede the previous release in the same event.
    auto continuing = [touch](int id) -> const QEventPoint * {
        const auto *p = id < 0 ? nullptr : touch->pointById(id);
        return p && p->state() != State::Pressed && p->state() != State::Released ? p : nullptr;
    };
    if (stickId >= 0 && !continuing(stickId)) {
        stickId = -1;
        stick = {};
        player.setMoveStick({});
    }
    if (!continuing(jumpId)) jumpId = -1;
    if (!continuing(actionId)) actionId = -1;

    // A normal release keeps the final look delta and queued jump for the
    // next game tick. Only cancellation should discard these pending inputs.
    const auto lookPos = [&](QPointF pos) { return (pos * (0.45 / ui.scale)).toPoint(); };
    if (lookId >= 0) {
        const auto *p = touch->pointById(lookId);
        if (p && (p->state() == State::Updated || p->state() == State::Released)) {
            const QPoint look = lookPos(p->position() - origin);
            const QPoint delta = look - lastLook;
            player.addLookDelta(delta.x(), delta.y());
            lastLook = look;
        }
        if (!continuing(lookId)) lookId = -1;
    }
    if (e->type() == QEvent::TouchEnd) {
        releaseContacts();
        return true;
    }

    for (const auto &point : touch->points()) {
        const int id = point.id();
        const QPointF pos = point.position() - origin;
        if (point.state() == State::Pressed) {
            if (!area.contains(pos))
                continue;
            if (dialogue->advance())
                continue;
            if (length(pos - ui.action) <= ui.actionRadius) {
                if (actionId < 0) {
                    actionId = id;
                    emit interactRequested();
                    if (!isVisible() || player.inPortalTransition())
                        return true;
                }
            } else if (length(pos - ui.jump) <= ui.jumpRadius) {
                if (jumpId < 0) {
                    jumpId = id;
                    player.queueJump();
                }
            } else if (length(pos - ui.base) <= ui.radius * 1.35) {
                if (stickId < 0)
                    stickId = id;
            } else if (lookId < 0 && point.position().x() >= window()->width() / 3.0) {
                // 按落指位置分区，滑过分界线时不切换手势。
                lookId = id;
                lastLook = lookPos(pos);
            }
        }
        if (id == stickId && point.state() != State::Stationary) {
            const QPointF axis = (pos - ui.base) / (ui.radius * .78);
            const qreal distance = length(axis);
            stick = axis / qMax(1., distance);
            constexpr qreal deadZone = .13;
            const qreal speed = qBound(0., (distance - deadZone) / (1 - deadZone), 1.);
            player.setMoveStick(speed > 0 ? axis * (speed / distance) : QPointF());
        }
    }
    // The Android frame loop already requests a full window repaint.
    return true;
}

void TouchControls::paintEvent(QPaintEvent *)
{
    const Layout ui(size());
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto circle = [&](QPointF center, qreal r, bool pressed, bool highlighted = false) {
        p.setPen(QPen(highlighted ? QColor(255, 214, 120, 230)
                                  : QColor(255, 255, 255, pressed ? 225 : 135), 2 * ui.scale));
        p.setBrush(pressed ? QColor(95, 106, 120, 178) : QColor(12, 16, 24, 90));
        p.drawEllipse(center, r, r);
    };
    circle(ui.base, ui.radius, false);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, stickId < 0 ? 95 : 190));
    p.drawEllipse(ui.base + stick * (ui.radius * .68), ui.radius * .37, ui.radius * .37);
    circle(ui.jump, ui.jumpRadius, jumpId >= 0);
    circle(ui.action, ui.actionRadius, actionId >= 0, !stage->interactionPrompt.isEmpty());
    QFont font = p.font();
    font.setPixelSize(qRound(20 * ui.scale));
    font.setBold(true);
    p.setFont(font);
    p.setPen(Qt::white);
    auto label = [&](QPointF c, const QString &text) {
        p.drawText(QRectF(c.x()-50, c.y()-25, 100, 50), Qt::AlignCenter, text);
    };
    label(ui.jump, QStringLiteral("跳跃"));
    label(ui.action, QStringLiteral("交互"));
}
