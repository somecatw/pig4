#include "lifesongview.h"

#include "itemdrag.h"
#include "lifesongart.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

class LifesongPanel : public ItemDropZone
{
public:
    explicit LifesongPanel(QWidget *parent = nullptr)
        : ItemDropZone(parent)
    {
        setFixedSize(LifesongArt::PanelSize, LifesongArt::PanelSize);
    }

    QString topShard;
    QString bottomShard;
    QVector<int> digits;
    QImage image;

    void setState(const QString &top, const QString &bottom,
                  const QVector<int> &values)
    {
        topShard = top;
        bottomShard = bottom;
        digits = values;
        image = LifesongArt::panelImage(topShard, bottomShard, digits);
        update();
    }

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

LifesongView::LifesongView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName("lifesongView");
    setStyleSheet(
        "QLabel#lifesongFeedback {"
        "  color: #f0d0cc;"
        "  font-size: 12px;"
        "  background: transparent;"
        "}"
        "QToolButton#lifesongClose {"
        "  background: transparent;"
        "  border: none;"
        "  color: #f0ece8;"
        "  font-size: 26px;"
        "}"
        "QToolButton#lifesongClose:hover { color: #ffd15c; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *panelRow = new QHBoxLayout();
    panelRow->setContentsMargins(0, 0, 0, 0);
    panelRow->addStretch(1);

    m_panel = new LifesongPanel(this);
    m_panel->setAcceptedIds({QStringLiteral("shard_pink"),
                             QStringLiteral("shard_orange")});
    m_panel->setHitTest([](const QPoint &pos) {
        return LifesongArt::topSlotPath().contains(pos)
            || LifesongArt::bottomSlotPath().contains(pos);
    });

    connect(m_panel, &ItemDropZone::itemDroppedAt, this,
            [this](const QString &id, const QPoint &pos) {
        int slot = -1;
        if (LifesongArt::topSlotPath().contains(pos))
            slot = 0;
        else if (LifesongArt::bottomSlotPath().contains(pos))
            slot = 1;
        if (slot < 0)
            return;
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(LifesongViewEvents::Place),
            {{QString::fromLatin1(LifesongViewEvents::Slot), slot},
             {QString::fromLatin1(LifesongViewEvents::ItemId), id}}
        });
    });
    connect(m_panel, &ItemDropZone::dropMissed, this, [this](const QString &) {
        setFeedback(QStringLiteral("要放到上方的矩形凹槽里。"));
    });
    connect(m_panel, &ItemDropZone::clickedAt, this, [this](const QPoint &pos) {
        if (LifesongArt::topSlotPath().contains(pos)) {
            if (!m_panel->topShard.isEmpty()) {
                emit viewEvent(PuzzleViewEvent{
                    QString::fromLatin1(LifesongViewEvents::Take),
                    {{QString::fromLatin1(LifesongViewEvents::Slot), 0}}
                });
            } else {
                setFeedback(QStringLiteral("把碎片拖到上面的三角槽里。"));
            }
            return;
        }
        if (LifesongArt::bottomSlotPath().contains(pos)) {
            if (!m_panel->bottomShard.isEmpty()) {
                emit viewEvent(PuzzleViewEvent{
                    QString::fromLatin1(LifesongViewEvents::Take),
                    {{QString::fromLatin1(LifesongViewEvents::Slot), 1}}
                });
            } else {
                setFeedback(QStringLiteral("把碎片拖到下面的三角槽里。"));
            }
            return;
        }
        for (int i = 0; i < 4; ++i) {
            if (LifesongArt::digitRect(i).contains(pos)) {
                emit viewEvent(PuzzleViewEvent{
                    QString::fromLatin1(LifesongViewEvents::Increment),
                    {{QString::fromLatin1(LifesongViewEvents::Index), i}}
                });
                return;
            }
        }
    });

    panelRow->addWidget(m_panel, 0, Qt::AlignCenter);
    panelRow->addStretch(1);
    root->addLayout(panelRow);
    root->addSpacing(2);

    m_feedback = new QLabel(this);
    m_feedback->setObjectName("lifesongFeedback");
    m_feedback->setAlignment(Qt::AlignCenter);
    m_feedback->setFixedHeight(22);
    root->addWidget(m_feedback);
    root->addSpacing(4);

    auto *closeButton = new QToolButton(this);
    closeButton->setObjectName("lifesongClose");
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

QWidget *LifesongView::appearanceWidget() const
{
    return m_panel;
}

void LifesongView::activateKey(int number)
{
    // 数字键 1~4 分别让对应的一位 +1，仅用于键盘/调试测试。
    if (number < 1 || number > 4)
        return;
    emit viewEvent(PuzzleViewEvent{
        QString::fromLatin1(LifesongViewEvents::Increment),
        {{QString::fromLatin1(LifesongViewEvents::Index), number - 1}}
    });
}

void LifesongView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(LifesongViewEvents::SetState)) {
        const QString top = event.payload.value(
            QString::fromLatin1(LifesongViewEvents::TopShard)).toString();
        const QString bottom = event.payload.value(
            QString::fromLatin1(LifesongViewEvents::BottomShard)).toString();
        QVector<int> digits(4, 0);
        const QVariantList values = event.payload.value(
            QString::fromLatin1(LifesongViewEvents::Digits)).toList();
        for (int i = 0; i < 4 && i < values.size(); ++i)
            digits[i] = values.at(i).toInt();
        applyState(top, bottom, digits);
        return;
    }

    if (event.type == QLatin1String(LifesongViewEvents::Feedback)) {
        const QString text = event.payload.value(
            QString::fromLatin1(LifesongViewEvents::Text)).toString();
        const int duration = event.payload.value(
            QString::fromLatin1(LifesongViewEvents::DurationMs), 1200).toInt();
        setFeedback(text, duration);
        return;
    }

    PuzzleView::applyEvent(event);
}

void LifesongView::applyState(const QString &topShard, const QString &bottomShard,
                              const QVector<int> &digits)
{
    m_panel->setState(topShard, bottomShard, digits);
    syncAppearance();
}

void LifesongView::setFeedback(const QString &text, int durationMs)
{
    m_feedback->setText(text);
    m_feedbackTimer->stop();
    if (durationMs > 0)
        m_feedbackTimer->start(durationMs);
}
