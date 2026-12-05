#include "shardpinkview.h"
#include "itemdrag.h"
#include "shardart.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

class ShardPinkPanel : public ItemDropZone
{
public:
    explicit ShardPinkPanel(QWidget *parent = nullptr)
        : ItemDropZone(parent)
    {
        setFixedSize(356, 356);
    }

    QImage image;

protected:
    void paintEvent(QPaintEvent *evt) override
    {
        QPainter painter(this);
        if (!image.isNull())
            painter.drawImage(rect(), image);
        painter.end();
        ItemDropZone::paintEvent(evt);
    }
};

} // namespace

ShardPinkPuzzleView::ShardPinkPuzzleView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName("shardPinkPuzzleView");
    setStyleSheet(
        "QLabel#shardPinkFeedback {"
        "  color: #e8c9ce;"
        "  font-size: 12px;"
        "  background: transparent;"
        "}"
        "QToolButton#shardPinkClose {"
        "  background: transparent;"
        "  border: none;"
        "  color: #f0ece8;"
        "  font-size: 26px;"
        "}"
        "QToolButton#shardPinkClose:hover { color: #ffd15c; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *panelRow = new QHBoxLayout();
    panelRow->setContentsMargins(0, 0, 0, 0);
    panelRow->addStretch(1);

    auto *panel = new ShardPinkPanel(this);
    m_panel = panel;

    panel->setHitTest([panel](const QPoint &pos) {
        const QRectF box = ShardArt::pinkPanelTriangleBox(panel->width());
        const QPainterPath path = ShardArt::pinkPath(box);
        return path.contains(pos)
            || path.boundingRect().adjusted(-8, -8, 8, 8).contains(pos);
    });
    connect(panel, &ItemDropZone::itemDropped, this, [this](const QString &id) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(ShardPinkViewEvents::Drop),
            {{QString::fromLatin1(ShardPinkViewEvents::ItemId), id}}
        });
    });
    connect(panel, &ItemDropZone::dropMissed, this, [this](const QString &) {
        showFeedback(QStringLiteral("要放到三角凹槽里。"));
    });
    connect(panel, &ItemDropZone::clicked, this, [this] {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(ShardPinkViewEvents::Take), {}
        });
    });

    panelRow->addWidget(panel, 0, Qt::AlignCenter);
    panelRow->addStretch(1);
    root->addLayout(panelRow);
    root->addSpacing(2);

    m_feedback = new QLabel(this);
    m_feedback->setObjectName("shardPinkFeedback");
    m_feedback->setAlignment(Qt::AlignCenter);
    m_feedback->setFixedHeight(22);
    root->addWidget(m_feedback);
    root->addSpacing(4);

    auto *closeButton = new QToolButton(this);
    closeButton->setObjectName("shardPinkClose");
    closeButton->setText(QStringLiteral("▼"));
    closeButton->setToolTip(QStringLiteral("关闭 (Esc)"));
    closeButton->setFixedSize(48, 36);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setAutoRaise(true);
    connect(closeButton, &QToolButton::clicked, this, &OverlayContent::closeRequested);
    root->addWidget(closeButton, 0, Qt::AlignHCenter);
    root->addStretch(1);

    m_feedbackTimer = new QTimer(this);
    m_feedbackTimer->setSingleShot(true);
    connect(m_feedbackTimer, &QTimer::timeout, this, [this] {
        m_feedback->clear();
    });
}

void ShardPinkPuzzleView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(ShardPinkViewEvents::SetState)) {
        m_filled = event.payload.value(
            QString::fromLatin1(ShardPinkViewEvents::Filled)).toBool();
        m_itemId = event.payload.value(
            QString::fromLatin1(ShardPinkViewEvents::ItemId)).toString();
        refresh();
        return;
    }
    if (event.type == QLatin1String(ShardPinkViewEvents::Feedback)) {
        const QString text = event.payload.value(
            QString::fromLatin1(ShardPinkViewEvents::Text)).toString();
        const int duration = event.payload.value(
            QString::fromLatin1(ShardPinkViewEvents::DurationMs), 1200).toInt();
        showFeedback(text, duration);
        return;
    }

    PuzzleView::applyEvent(event);
}

void ShardPinkPuzzleView::refresh()
{
    auto *panel = static_cast<ShardPinkPanel *>(m_panel);
    panel->image = ShardArt::pinkPanelImage(m_filled, panel->width());

    if (m_filled || m_itemId.isEmpty())
        panel->clearAcceptedIds();
    else
        panel->setAcceptedId(m_itemId);
    panel->setToolTip(m_filled ? QStringLiteral("点击取走粉色碎片")
                               : QStringLiteral("把粉色碎片拖回凹槽"));
    panel->update();

    syncAppearance();
}

void ShardPinkPuzzleView::showFeedback(const QString &text, int durationMs)
{
    m_feedback->setText(text);
    m_feedbackTimer->stop();
    if (durationMs > 0)
        m_feedbackTimer->start(durationMs);
}
