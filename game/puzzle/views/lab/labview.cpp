#include "labview.h"

#include "itemdrag.h"
#include "labart.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <functional>

class LabPanel : public ItemDropZone
{
public:
    explicit LabPanel(QWidget *parent = nullptr)
        : ItemDropZone(parent)
    {
        setFixedSize(LabArt::PanelSize, LabArt::PanelSize);
        setHitTest([](const QPoint &pos) {
            return LabArt::readerHitRect().contains(pos);
        });
        connect(this, &ItemDropZone::itemDroppedAt, this,
                [this](const QString &id, const QPoint &) {
            if (m_readerOpen && m_offset >= LabArt::PanelSize
                && id == QStringLiteral("idcard") && m_swipeHandler) {
                m_swipeHandler();
            }
        });
    }

    void setTileHandler(std::function<void(int)> handler)
    {
        m_tileHandler = std::move(handler);
    }

    void setResetHandler(std::function<void()> handler)
    {
        m_resetHandler = std::move(handler);
    }

    void setSwipeHandler(std::function<void()> handler)
    {
        m_swipeHandler = std::move(handler);
    }

    void setOpenFinishedHandler(std::function<void()> handler)
    {
        m_openFinishedHandler = std::move(handler);
    }

    void setState(const QVector<int> &board, bool readerOpen, bool animateOpen)
    {
        m_board = board;
        m_gridImage = LabArt::gridPanelImage(m_board);

        if (readerOpen && !m_readerOpen) {
            m_readerOpen = true;
            clearAcceptedIds();
            if (animateOpen)
                startOpen();
            else
                m_offset = LabArt::PanelSize;
        } else if (!readerOpen) {
            m_readerOpen = false;
            clearAcceptedIds();
            m_offset = 0.0;
        }

        updateDropTarget();
        updateCursor();
        update();
    }

protected:
    void paintEvent(QPaintEvent *evt) override
    {
        QPainter painter(this);
        painter.drawImage(0, 0, LabArt::readerImage());
        if (m_offset < LabArt::PanelSize) {
            painter.save();
            painter.translate(0.0, -m_offset);
            painter.drawImage(0, 0, m_gridImage);
            painter.restore();
        }
        painter.end();
        ItemDropZone::paintEvent(evt);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton) {
            QWidget::mousePressEvent(event);
            return;
        }

        const QPoint pos = event->position().toPoint();
        if (m_readerOpen && m_offset >= LabArt::PanelSize) {
            if (LabArt::readerHitRect().contains(pos) && m_swipeHandler)
                m_swipeHandler();
            event->accept();
            return;
        }

        if (!m_readerOpen && m_offset <= 0.0) {
            if (LabArt::resetRect().contains(pos)) {
                if (m_resetHandler)
                    m_resetHandler();
                event->accept();
                return;
            }
            for (int i = 0; i < 9; ++i) {
                if (LabArt::gridCellRect(i).contains(pos)) {
                    if (m_tileHandler)
                        m_tileHandler(i);
                    event->accept();
                    return;
                }
            }
        }
        QWidget::mousePressEvent(event);
    }

private:
    QVector<int> m_board;
    QImage m_gridImage;
    QVariantAnimation *m_animation = nullptr;
    bool m_readerOpen = false;
    qreal m_offset = 0.0;
    std::function<void(int)> m_tileHandler;
    std::function<void()> m_resetHandler;
    std::function<void()> m_swipeHandler;
    std::function<void()> m_openFinishedHandler;

    void startOpen()
    {
        if (m_animation != nullptr)
            m_animation->stop();
        m_animation = new QVariantAnimation(this);
        m_animation->setStartValue(0.0);
        m_animation->setEndValue(double(LabArt::PanelSize));
        m_animation->setDuration(620);
        m_animation->setEasingCurve(QEasingCurve::InOutCubic);
        connect(m_animation, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &value) {
            m_offset = value.toReal();
            update();
        });
        connect(m_animation, &QVariantAnimation::finished, this, [this] {
            m_offset = LabArt::PanelSize;
            m_animation->deleteLater();
            m_animation = nullptr;
            updateDropTarget();
            updateCursor();
            update();
            if (m_openFinishedHandler)
                m_openFinishedHandler();
        });
        m_animation->start();
        updateCursor();
    }

    void updateDropTarget()
    {
        if (m_readerOpen && m_offset >= LabArt::PanelSize)
            setAcceptedId(QStringLiteral("idcard"));
        else
            clearAcceptedIds();
    }

    void updateCursor()
    {
        if (m_readerOpen && m_offset >= LabArt::PanelSize)
            setCursor(Qt::PointingHandCursor);
        else
            setCursor(Qt::ArrowCursor);
    }
};

LabView::LabView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName("labView");
    setStyleSheet(
        "QLabel#labFeedback {"
        "  color: #d7d7d7;"
        "  font-size: 12px;"
        "  background: transparent;"
        "}"
        "QToolButton#labClose {"
        "  background: transparent;"
        "  border: none;"
        "  color: #f0ece8;"
        "  font-size: 26px;"
        "}"
        "QToolButton#labClose:hover { color: #ffd15c; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *panelRow = new QHBoxLayout();
    panelRow->setContentsMargins(0, 0, 0, 0);
    panelRow->addStretch(1);

    m_panel = new LabPanel(this);
    m_panel->setTileHandler([this](int index) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(LabViewEvents::Slide),
            {{QString::fromLatin1(LabViewEvents::Index), index}}
        });
    });
    m_panel->setResetHandler([this] {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(LabViewEvents::Reset), {}
        });
    });
    m_panel->setSwipeHandler([this] {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(LabViewEvents::Swipe),
            {{QString::fromLatin1(LabViewEvents::ItemId),
              QStringLiteral("idcard")}}
        });
    });
    connect(m_panel, &ItemDropZone::dropMissed, this, [this](const QString &) {
        setFeedback(QStringLiteral("把门禁卡拖到刷卡器上。"));
    });
    m_panel->setOpenFinishedHandler([this] { syncAppearance(); });

    panelRow->addWidget(m_panel, 0, Qt::AlignCenter);
    panelRow->addStretch(1);
    root->addLayout(panelRow);
    root->addSpacing(2);

    m_feedback = new QLabel(this);
    m_feedback->setObjectName("labFeedback");
    m_feedback->setAlignment(Qt::AlignCenter);
    m_feedback->setFixedHeight(22);
    root->addWidget(m_feedback);
    root->addSpacing(4);

    auto *closeButton = new QToolButton(this);
    closeButton->setObjectName("labClose");
    closeButton->setText(QStringLiteral("▼"));
    closeButton->setToolTip(QStringLiteral("关闭 (Esc)"));
    closeButton->setFixedSize(48, 36);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setAutoRaise(true);
    connect(closeButton, &QToolButton::clicked, this, &PuzzleView::closeRequested);
    root->addWidget(closeButton, 0, Qt::AlignHCenter);
    root->addStretch(1);

    m_feedbackTimer = new QTimer(this);
    m_feedbackTimer->setSingleShot(true);
    connect(m_feedbackTimer, &QTimer::timeout, this, [this] {
        m_feedback->clear();
    });
}

QWidget *LabView::appearanceWidget() const
{
    return m_panel;
}

void LabView::activateKey(int number)
{
    if (number < 1 || number > 9)
        return;
    emit viewEvent(PuzzleViewEvent{
        QString::fromLatin1(LabViewEvents::Slide),
        {{QString::fromLatin1(LabViewEvents::Index), number - 1}}
    });
}

void LabView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(LabViewEvents::SetState)) {
        QVector<int> board(9, 0);
        const QVariantList values = event.payload.value(
            QString::fromLatin1(LabViewEvents::Board)).toList();
        for (int i = 0; i < 9 && i < values.size(); ++i)
            board[i] = values.at(i).toInt();
        const bool readerOpen = event.payload.value(
            QString::fromLatin1(LabViewEvents::ReaderOpen)).toBool();
        applyState(board, readerOpen);
        return;
    }

    if (event.type == QLatin1String(LabViewEvents::Feedback)) {
        const QString text = event.payload.value(
            QString::fromLatin1(LabViewEvents::Text)).toString();
        const int duration = event.payload.value(
            QString::fromLatin1(LabViewEvents::DurationMs), 1400).toInt();
        setFeedback(text, duration);
        return;
    }

    PuzzleView::applyEvent(event);
}

void LabView::applyState(const QVector<int> &board, bool readerOpen)
{
    // 第一次状态用于重建界面，直接显示当前状态；之后 关闭 -> 滑开 才播放动画。
    const bool animateOpen = !m_firstState;
    m_firstState = false;
    m_panel->setState(board, readerOpen, animateOpen);
    syncAppearance();
}

void LabView::setFeedback(const QString &text, int durationMs)
{
    m_feedback->setText(text);
    m_feedbackTimer->stop();
    if (durationMs > 0)
        m_feedbackTimer->start(durationMs);
}
