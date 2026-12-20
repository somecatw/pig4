#include "moonview.h"

#include "itemdrag.h"
#include "moonart.h"

#include <QElapsedTimer>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace
{
qreal easeInOut(qreal t)
{
    const qreal c = qBound(0.0, t, 1.0);
    return c * c * (3.0 - 2.0 * c);
}

// 一块板的下滑进度。0 = 原位，1 = 完全滑开。
class Slide
{
public:
    void animateTo(qreal target, bool animate)
    {
        // 目标没变就不要打断正在进行的滑动，否则连续点击数字格会一直重启动画。
        if (running && qFuzzyCompare(to + 1.0, target + 1.0))
            return;
        if (!animate || qFuzzyCompare(value + 1.0, target + 1.0)) {
            value = target;
            running = false;
            return;
        }
        from = value;
        to = target;
        clock.restart();
        running = true;
    }

    void tick()
    {
        if (!running)
            return;
        const qreal t = qBound(
            0.0, clock.elapsed() / qreal(MoonArt::SlideDurationMs), 1.0);
        value = from + (to - from) * easeInOut(t);
        if (t >= 1.0) {
            value = to;
            running = false;
        }
    }

    qreal value = 0.0;
    bool running = false;

private:
    qreal from = 0.0;
    qreal to = 0.0;
    QElapsedTimer clock;
};
} // namespace

class MoonPanel : public ItemDropZone
{
    Q_OBJECT
public:
    explicit MoonPanel(QWidget *parent = nullptr)
        : ItemDropZone(parent)
    {
        setFixedSize(MoonArt::CanvasWidth, MoonArt::CanvasHeight);
        setMouseTracking(true);
        setHitTest([](const QPoint &pos) {
            return MoonArt::slotHitRect().contains(QPointF(pos));
        });

        m_animTimer.setInterval(16);
        connect(&m_animTimer, &QTimer::timeout, this, &MoonPanel::tick);

        connect(this, &ItemDropZone::clickedAt, this, [this](const QPoint &pos) {
            if (m_cover.running || m_board.running)
                return;
            if (m_state.moonInserted && !m_state.secondOpen) {
                for (int i = 0; i < MoonArt::DigitCount; ++i) {
                    if (MoonArt::digitRect(i, m_state.boardSlide)
                            .contains(QPointF(pos))) {
                        emit digitClicked(i);
                        return;
                    }
                }
            }
            if (m_state.solved && !m_state.keyTaken
                && MoonArt::keyRect().contains(QPointF(pos))) {
                emit keyClicked();
            } else if (m_state.secondOpen && !m_state.batteryTaken
                       && MoonArt::batteryRect().contains(QPointF(pos))) {
                emit batteryClicked();
            }
        });
    }

    void setState(const MoonArt::State &state, const QString &moonItem,
                  bool animate)
    {
        const int hoverDigit = m_state.hoverDigit;
        const bool hoverKey = m_state.hoverKey;
        const bool hoverBattery = m_state.hoverBattery;

        m_state = state;
        m_cover.animateTo(state.moonInserted ? 1.0 : 0.0, animate);
        m_board.animateTo(state.boardTarget(), animate);
        m_state.coverSlide = m_cover.value;
        m_state.boardSlide = m_board.value;
        m_state.hoverDigit = hoverDigit;
        m_state.hoverKey = hoverKey;
        m_state.hoverBattery = hoverBattery;

        // 积木已经放进去以后不再接受拖放。
        if (state.moonInserted || moonItem.isEmpty())
            clearAcceptedIds();
        else
            setAcceptedId(moonItem);

        if (m_cover.running || m_board.running)
            m_animTimer.start();
        else
            m_animTimer.stop();
        update();
    }

signals:
    void digitClicked(int index);
    void keyClicked();
    void batteryClicked();
    void animationFinished();

protected:
    void paintEvent(QPaintEvent *evt) override
    {
        QPainter painter(this);
        MoonArt::paint(painter, QRectF(rect()), m_state);
        painter.end();
        ItemDropZone::paintEvent(evt);
    }

    void mouseMoveEvent(QMouseEvent *evt) override
    {
        updateHover(evt->position());
    }

    void leaveEvent(QEvent *) override
    {
        if (m_state.hoverDigit == -1 && !m_state.hoverKey && !m_state.hoverBattery)
            return;
        m_state.hoverDigit = -1;
        m_state.hoverKey = false;
        m_state.hoverBattery = false;
        setCursor(Qt::ArrowCursor);
        update();
    }

private:
    void updateHover(const QPointF &pos)
    {
        int digit = -1;
        if (m_state.moonInserted && !m_state.secondOpen) {
            for (int i = 0; i < MoonArt::DigitCount; ++i) {
                if (MoonArt::digitRect(i, m_state.boardSlide).contains(pos)) {
                    digit = i;
                    break;
                }
            }
        }
        const bool key = m_state.solved && !m_state.keyTaken && MoonArt::keyRect().contains(pos);
        const bool battery = m_state.secondOpen && !m_state.batteryTaken
            && MoonArt::batteryRect().contains(pos);
        if (digit == m_state.hoverDigit && key == m_state.hoverKey && battery == m_state.hoverBattery)
            return;
        m_state.hoverDigit = digit;
        m_state.hoverKey = key;
        m_state.hoverBattery = battery;
        setCursor((digit >= 0 || key || battery) ? Qt::PointingHandCursor
                                      : Qt::ArrowCursor);
        update();
    }

    void tick()
    {
        m_cover.tick();
        m_board.tick();
        m_state.coverSlide = m_cover.value;
        m_state.boardSlide = m_board.value;
        update();
        if (m_cover.running || m_board.running)
            return;
        m_animTimer.stop();
        emit animationFinished();
    }

    MoonArt::State m_state;
    Slide m_cover;
    Slide m_board;
    QTimer m_animTimer;
};

MoonPuzzleView::MoonPuzzleView(QWidget *parent)
    : PuzzleView(parent)
{
    setStyleSheet(QStringLiteral("background-color: rgba(8, 9, 12, 220);"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->addStretch(1);

    m_panel = new MoonPanel(this);
    root->addWidget(m_panel, 0, Qt::AlignCenter);
    root->addSpacing(6);

    auto *closeButton = new QToolButton(this);
    closeButton->setText(QStringLiteral("▼"));
    closeButton->setToolTip(QStringLiteral("关闭 (Esc)"));
    closeButton->setFixedSize(48, 32);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setAutoRaise(true);
    closeButton->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; border: none;"
        " color: #f0ece8; font-size: 22px; }"
        "QToolButton:hover { color: #ffd15c; }"));
    connect(closeButton, &QToolButton::clicked, this,
            &PuzzleView::closeRequested);
    root->addWidget(closeButton, 0, Qt::AlignHCenter);
    root->addStretch(1);

    connect(m_panel, &MoonPanel::digitClicked, this, [this](int index) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(MoonViewEvents::Increment),
            {{QString::fromLatin1(MoonViewEvents::Index), index}}});
    });
    connect(m_panel, &MoonPanel::batteryClicked, this, [this] {
        emit viewEvent({MoonViewEvents::TakeBattery, {}});
    });
    connect(m_panel, &MoonPanel::keyClicked, this, [this] {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(MoonViewEvents::TakeKey), {}});
    });
    connect(m_panel, &ItemDropZone::itemDroppedAt, this,
            [this](const QString &id, const QPoint &) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(MoonViewEvents::Place),
            {{QString::fromLatin1(MoonViewEvents::ItemId), id}}});
    });
    connect(m_panel, &MoonPanel::animationFinished, this, [this] {
        // 滑开动画结束，把最终外观同步给世界里的 sprite。
        syncAppearance();
    });
}

QWidget *MoonPuzzleView::appearanceWidget() const
{
    return m_panel;
}

void MoonPuzzleView::activateKey(int number)
{
    if (number < 1 || number > MoonArt::DigitCount)
        return;
    emit viewEvent(PuzzleViewEvent{
        QString::fromLatin1(MoonViewEvents::Increment),
        {{QString::fromLatin1(MoonViewEvents::Index), number - 1}}});
}

void MoonPuzzleView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type != QLatin1String(MoonViewEvents::SetState))
        return;

    MoonArt::State state;
    state.secondOpen = event.payload.value(MoonViewEvents::SecondOpen).toBool();
    state.batteryTaken = event.payload.value(MoonViewEvents::BatteryTaken).toBool();
    state.moonInserted = event.payload.value(
        QString::fromLatin1(MoonViewEvents::MoonInserted)).toBool();
    state.solved = event.payload.value(
        QString::fromLatin1(MoonViewEvents::Solved)).toBool();
    state.keyTaken = event.payload.value(
        QString::fromLatin1(MoonViewEvents::KeyTaken)).toBool();
    state.code5 = event.payload.value(
        QString::fromLatin1(MoonViewEvents::Code5)).toString();

    QVector<int> digits(MoonArt::DigitCount, 0);
    const QVariantList values = event.payload.value(
        QString::fromLatin1(MoonViewEvents::Digits)).toList();
    for (int i = 0; i < MoonArt::DigitCount && i < values.size(); ++i)
        digits[i] = values.at(i).toInt();
    state.digits = digits;

    const QString moonItem = event.payload.value(
        QString::fromLatin1(MoonViewEvents::MoonItem)).toString();

    const bool animate = m_receivedState;
    m_receivedState = true;
    m_panel->setState(state, moonItem, animate);
    // 每次状态变化都把外观同步给世界里的 sprite，和其他 puzzle view 一致。
    syncAppearance();
}

#include "moonview.moc"
