#include "poolkeypadview.h"
#include "poolart.h"

#include <QMouseEvent>
#include <QPropertyAnimation>

PoolKeypadView::PoolKeypadView(QWidget *parent)
    : KeypadPuzzleView(parent, KeypadTheme::Blue)
{
    setObjectName("poolKeypadView");
}

void PoolKeypadView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type != QLatin1String(PoolKeypadViewEvents::SetState)) {
        KeypadPuzzleView::applyEvent(event);
        return;
    }

    using namespace PoolKeypadViewEvents;
    if (!event.payload.value(Unlocked).toBool())
        return;

    const bool taken = event.payload.value(CardTaken).toBool();
    const bool hidden = event.payload.value(Hidden).toBool();
    m_panel->setPixmap(QPixmap::fromImage(PoolArt::openImage(!taken, hidden)));
    // 单键已在 pressed 事件中锁定。禁用整个 QLabel 会让 Qt 把滑盖变成灰度图。
    m_face->setAttribute(Qt::WA_TransparentForMouseEvents);

    const auto reveal = [this, taken] {
        m_face->hide();
        if (!taken) {
            m_panel->setCursor(Qt::PointingHandCursor);
            m_panel->installEventFilter(this);
        }
    };
    if (!event.payload.value(Animate).toBool()) {
        reveal();
        return;
    }

    setFeedback(QStringLiteral("密码正确。"), 1600);
    auto *slide = new QPropertyAnimation(m_face, "pos", this);
    slide->setEndValue(QPoint(-m_face->width(), 0));
    slide->setDuration(650);
    slide->setEasingCurve(QEasingCurve::InOutCubic);
    connect(slide, &QPropertyAnimation::finished, this, reveal);
    slide->start(QAbstractAnimation::DeleteWhenStopped);
}

bool PoolKeypadView::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_panel && event->type() == QEvent::MouseButtonPress
        && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        emit viewEvent({PoolKeypadViewEvents::Click, {}});
        return true;
    }
    return KeypadPuzzleView::eventFilter(watched, event);
}
