#include "shardpinkview.h"
#include "itemdrag.h"
#include "shardart.h"

#include <QHBoxLayout>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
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

    // 点击和拖放共用碎片轮廓，沿边缘留 8 像素触控余量。
    const auto path = ShardArt::pinkPath(ShardArt::pinkPanelTriangleBox(panel->width()));
    QPainterPathStroker stroke;
    stroke.setWidth(16);
    const auto hitSlot = [area = path.united(stroke.createStroke(path))](const QPoint &pos) {
        return area.contains(pos);
    };
    panel->setHitTest(hitSlot);
    connect(panel, &ItemDropZone::itemDropped, this, [this](const QString &id) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(ShardPinkViewEvents::Drop),
            {{QString::fromLatin1(ShardPinkViewEvents::ItemId), id}}
        });
    });
    connect(panel, &ItemDropZone::clickedAt, this, [this, hitSlot](const QPoint &pos) {
        if (!hitSlot(pos))
            return;
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(ShardPinkViewEvents::Take), {}
        });
    });

    panelRow->addWidget(panel, 0, Qt::AlignCenter);
    panelRow->addStretch(1);
    root->addLayout(panelRow);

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
    panel->update();

    syncAppearance();
}
