#include "billardview.h"
#include "billardart.h"

#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QVariantAnimation>
#include <QVBoxLayout>

class BillardPanel : public QWidget
{
    Q_OBJECT
public:
    explicit BillardPanel(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(BillardArt::PanelSize, BillardArt::PanelHeight);
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
        m_slide.setStartValue(0.);
        m_slide.setEndValue(1.);
        m_slide.setDuration(260);
        m_slide.setEasingCurve(QEasingCurve::OutCubic);
        connect(&m_slide, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            m_progress = value.toReal();
            update();
        });
    }

    void setState(const QStringList &words, bool unlocked, bool open, bool taken)
    {
        const bool slide = !m_words.isEmpty() && !m_open && open;
        m_words = words;
        m_unlocked = unlocked;
        m_open = open;
        m_taken = taken;
        if (unlocked)
            m_hoverRow = m_hoverCol = m_flashRow = m_flashCol = -1;
        if (slide)
            m_slide.start();
        else
            m_progress = open ? 1. : 0.;
        setCursor(open ? Qt::ArrowCursor : Qt::PointingHandCursor);
        update();
    }

    void setFlash(int row, int col)
    {
        m_flashRow = row;
        m_flashCol = col;
        update();
    }

    bool overLens(const QPointF &pos) const
    {
        return m_open && !m_taken && m_progress >= 1.
            && BillardArt::magnifierRect(rect()).contains(pos);
    }

signals:
    void cellClicked(int row, int col);
    void openRequested();
    void collectRequested();
    void outsideClicked();

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        BillardArt::paintPanel(p, QRectF(rect()), m_words, m_progress, m_taken,
                               m_flashRow, m_flashCol,
                               m_hoverRow, m_hoverCol);
    }

    void mouseMoveEvent(QMouseEvent *evt) override
    {
        const bool overCover = BillardArt::coverRect(rect(), m_progress).contains(evt->position());
        setCursor((!m_open && overCover) || overLens(evt->position())
                  ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (m_unlocked)
            return;
        int hr = -1, hc = -1;
        hitTest(evt->position(), hr, hc);
        if (hr != m_hoverRow || hc != m_hoverCol) {
            m_hoverRow = hr;
            m_hoverCol = hc;
            update();
        }
    }

    void leaveEvent(QEvent *) override
    {
        if (m_hoverRow != -1 || m_hoverCol != -1) {
            m_hoverRow = -1;
            m_hoverCol = -1;
            update();
        }
    }

    void mousePressEvent(QMouseEvent *evt) override
    {
        if (evt->button() != Qt::LeftButton)
            return;
        if (m_open) {
            if (overLens(evt->position()))
                emit collectRequested();
            return;
        }
        if (!BillardArt::coverRect(rect(), 0).contains(evt->position())) {
            emit outsideClicked();
            return;
        }
        if (m_unlocked) {
            emit openRequested();
            return;
        }
        int r = -1, c = -1;
        if (hitTest(evt->position(), r, c))
            emit cellClicked(r, c);
    }

private:
    bool hitTest(const QPointF &pos, int &outRow, int &outCol) const
    {
        const QRectF panelRect(rect());
        for (int r = 0; r < BillardArt::GridSize; ++r) {
            for (int c = 0; c < BillardArt::GridSize; ++c) {
                if (BillardArt::cellRect(r, c, panelRect).contains(pos)) {
                    outRow = r;
                    outCol = c;
                    return true;
                }
            }
        }
        return false;
    }

    QStringList m_words;
    QVariantAnimation m_slide;
    qreal m_progress = 0;
    bool m_unlocked = false;
    bool m_open = false;
    bool m_taken = false;
    int m_flashRow = -1;
    int m_flashCol = -1;
    int m_hoverRow = -1;
    int m_hoverCol = -1;
};

BillardPuzzleView::BillardPuzzleView(QWidget *parent)
    : PuzzleView(parent)
{
    setFocusPolicy(Qt::StrongFocus);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addStretch(1);

    m_feedback = new QLabel(this);
    m_feedback->setStyleSheet("color: #ffe6ba; font-size: 18px;");
    m_feedback->setFixedHeight(32);
    layout->addWidget(m_feedback, 0, Qt::AlignCenter);

    m_panel = new BillardPanel(this);
    connect(m_panel, &BillardPanel::outsideClicked, this, &PuzzleView::closeRequested);
    layout->addWidget(m_panel, 0, Qt::AlignCenter);
    layout->addStretch(1);

    m_flashTimer = new QTimer(this);
    m_flashTimer->setSingleShot(true);
    connect(m_flashTimer, &QTimer::timeout, this, [this] {
        m_panel->setFlash(-1, -1);
    });

    connect(m_panel, &BillardPanel::cellClicked, this, [this](int row, int col) {
        m_feedback->clear();
        m_panel->setFlash(row, col);
        m_flashTimer->start(260);
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(BillardViewEvents::Click),
            {{QString::fromLatin1(BillardViewEvents::Row), row},
             {QString::fromLatin1(BillardViewEvents::Col), col}}
        });
    });
    connect(m_panel, &BillardPanel::openRequested, this, [this] {
        emit viewEvent({BillardViewEvents::Open, {}});
    });
    connect(m_panel, &BillardPanel::collectRequested, this, [this] {
        emit viewEvent({BillardViewEvents::Collect, {}});
    });
}

QWidget *BillardPuzzleView::appearanceWidget() const
{
    return m_panel;
}

void BillardPuzzleView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == BillardViewEvents::Wrong) {
        m_feedback->setText("密码错误。");
    } else if (event.type == BillardViewEvents::SetState) {
        const bool unlocked = event.payload.value("unlocked").toBool();
        const bool open = event.payload.value("open").toBool();
        const bool taken = event.payload.value("taken").toBool();
        if (unlocked && !open)
            m_feedback->setText("密码正确。点击面板打开暗格。");
        else if (open && !taken)
            m_feedback->setText("打开了暗格。");
        else
            m_feedback->clear();
        m_panel->setState(event.payload.value(BillardViewEvents::Words).toStringList(),
                          unlocked, open, taken);
    }
}

void BillardPuzzleView::keyPressEvent(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_Escape) {
        emit closeRequested();
        evt->accept();
        return;
    }
    PuzzleView::keyPressEvent(evt);
}

#include "billardview.moc"
