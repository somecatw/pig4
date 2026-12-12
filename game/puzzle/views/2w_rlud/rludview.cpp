#include "rludview.h"
#include "rludart.h"

#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QVBoxLayout>

class RludPanel : public QWidget
{
    Q_OBJECT
public:
    explicit RludPanel(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(RludArt::CanvasWidth, RludArt::CanvasHeight);
        setMouseTracking(true);
        m_animTimer.setInterval(16);
        connect(&m_animTimer, &QTimer::timeout, this, &RludPanel::tickAnimation);
    }

    void setState(const QVector<int> &digits, const RludArt::Groups &groups,
                  bool solved, bool batteryTaken, bool animate)
    {
        const bool wasSolved = m_solved;
        m_digits = digits;
        m_groups = groups;
        m_solved = solved;
        m_batteryTaken = batteryTaken;

        if (!m_solved) {
            m_animTimer.stop();
            m_slide = 0.0;
        } else if (!animate || wasSolved) {
            m_animTimer.stop();
            m_slide = 1.0;
        } else {
            m_slide = 0.0;
            m_animClock.restart();
            m_animTimer.start();
        }
        update();
    }

    bool canTakeBattery() const
    {
        return m_solved && !m_batteryTaken && m_slide >= 1.0;
    }

signals:
    void digitClicked(int index);
    void batteryClicked();
    void animationFinished();

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        RludArt::paint(p, QRectF(rect()), m_digits, m_groups, m_slide,
                       m_solved, m_batteryTaken, m_hoverDigit, m_hoverBattery);
    }

    void mouseMoveEvent(QMouseEvent *evt) override
    {
        updateHover(evt->position());
    }

    void leaveEvent(QEvent *) override
    {
        if (m_hoverDigit != -1 || m_hoverBattery) {
            m_hoverDigit = -1;
            m_hoverBattery = false;
            setCursor(Qt::ArrowCursor);
            update();
        }
    }

    void mousePressEvent(QMouseEvent *evt) override
    {
        if (evt->button() != Qt::LeftButton)
            return;
        if (m_hoverDigit >= 0) {
            emit digitClicked(m_hoverDigit);
            return;
        }
        if (m_hoverBattery)
            emit batteryClicked();
    }

private:
    void updateHover(const QPointF &pos)
    {
        int digit = -1;
        bool battery = false;
        if (!m_solved) {
            const QRectF board = RludArt::boardRect(m_slide);
            for (int i = 0; i < RludArt::DigitCount; ++i) {
                if (RludArt::digitRect(i, board).contains(pos)) {
                    digit = i;
                    break;
                }
            }
        } else if (!m_batteryTaken && m_slide >= 1.0
                   && RludArt::batteryRect().contains(pos)) {
            battery = true;
        }

        if (digit == m_hoverDigit && battery == m_hoverBattery)
            return;
        m_hoverDigit = digit;
        m_hoverBattery = battery;
        setCursor((digit >= 0 || battery) ? Qt::PointingHandCursor
                                          : Qt::ArrowCursor);
        update();
    }

    void tickAnimation()
    {
        const qreal t = qBound(0.0, m_animClock.elapsed() / 420.0, 1.0);
        m_slide = t;
        update();
        if (t >= 1.0) {
            m_animTimer.stop();
            emit animationFinished();
        }
    }

    QVector<int> m_digits{0, 0, 0, 0};
    RludArt::Groups m_groups;
    bool m_solved = false;
    bool m_batteryTaken = false;
    qreal m_slide = 0.0;
    int m_hoverDigit = -1;
    bool m_hoverBattery = false;
    QTimer m_animTimer;
    QElapsedTimer m_animClock;
};

RludPuzzleView::RludPuzzleView(QWidget *parent)
    : PuzzleView(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet(QStringLiteral("background-color: rgba(8, 9, 12, 220);"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->addStretch(1);

    m_panel = new RludPanel(this);
    layout->addWidget(m_panel, 0, Qt::AlignCenter);
    layout->addStretch(1);

    connect(m_panel, &RludPanel::digitClicked, this, [this](int index) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(RludViewEvents::Increment),
            {{QString::fromLatin1(RludViewEvents::Index), index}}
        });
    });
    connect(m_panel, &RludPanel::batteryClicked, this, [this] {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(RludViewEvents::TakeBattery), {}
        });
    });
    connect(m_panel, &RludPanel::animationFinished, this, [this] {
        emit appearanceChanged(renderAppearance());
    });
}

QWidget *RludPuzzleView::appearanceWidget() const
{
    return m_panel;
}

void RludPuzzleView::activateKey(int number)
{
    if (number >= 1 && number <= RludArt::DigitCount) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(RludViewEvents::Increment),
            {{QString::fromLatin1(RludViewEvents::Index), number - 1}}
        });
    } else if (number == 5 && m_panel->canTakeBattery()) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(RludViewEvents::TakeBattery), {}
        });
    }
}

void RludPuzzleView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type != QLatin1String(RludViewEvents::SetState))
        return;

    const QVariantList rawDigits = event.payload.value(
        QString::fromLatin1(RludViewEvents::Digits)).toList();
    QVector<int> digits(4, 0);
    for (int i = 0; i < qMin(rawDigits.size(), 4); ++i)
        digits[i] = rawDigits.at(i).toInt();

    RludArt::Groups groups;
    const QVariantList rawGroups = event.payload.value(
        QString::fromLatin1(RludViewEvents::Groups)).toList();
    for (const QVariant &value : rawGroups) {
        const QVariantMap map = value.toMap();
        RludArt::Group group;
        const QStringList moves = map.value(QStringLiteral("moves"))
                                      .toStringList();
        for (const QString &move : moves)
            group.moves.push_back(move);
        const QVariantList starts = map.value(QStringLiteral("starts")).toList();
        for (const QVariant &start : starts)
            group.starts.push_back(start.toInt());
        groups.push_back(group);
    }

    const bool solved = event.payload.value(
        QString::fromLatin1(RludViewEvents::Solved)).toBool();
    const bool batteryTaken = event.payload.value(
        QString::fromLatin1(RludViewEvents::BatteryTaken)).toBool();

    const bool animate = m_receivedState;
    m_receivedState = true;
    m_panel->setState(digits, groups, solved, batteryTaken, animate);
}

void RludPuzzleView::keyPressEvent(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_Escape) {
        emit closeRequested();
        evt->accept();
        return;
    }
    PuzzleView::keyPressEvent(evt);
}

#include "rludview.moc"
