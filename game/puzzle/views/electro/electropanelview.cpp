#include "electropanelview.h"
#include "electroart.h"

#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>
#include <functional>

class ElectroPanelWidget : public QWidget
{
public:
    using ToggleHandler = std::function<void(int)>;

    explicit ElectroPanelWidget(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(ElectroArt::CanvasWidth, ElectroArt::CanvasHeight);
        setCursor(Qt::PointingHandCursor);
    }

    void setState(int bits, bool solved)
    {
        m_bits = bits;
        m_solved = solved;
        update();
    }

    void setToggleHandler(ToggleHandler handler) { m_toggle = std::move(handler); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.drawImage(rect(), ElectroArt::panelImage(m_bits));
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (m_solved || event->button() != Qt::LeftButton || !m_toggle)
            return;
        const int index = hitTest(event->position());
        if (index >= 0)
            m_toggle(index);
    }

private:
    int hitTest(const QPointF &pos) const
    {
        constexpr qreal radius = 27.0;
        for (int i = 0; i < 8; ++i) {
            const qreal dx = pos.x() - ElectroArt::lightCenterX(i % 4);
            const qreal dy = pos.y() - ElectroArt::lightCenterY(i / 4);
            if (dx * dx + dy * dy <= radius * radius)
                return i;
        }
        return -1;
    }

    int m_bits = 0;
    bool m_solved = false;
    ToggleHandler m_toggle;
};

ElectroPanelView::ElectroPanelView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName("electroPanelView");
    setStyleSheet(
        "QToolButton#puzzleClose {"
        "  background: transparent;"
        "  border: none;"
        "  color: #f0ece8;"
        "  font-size: 26px;"
        "}"
        "QToolButton#puzzleClose:hover { color: #ffd15c; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *panelRow = new QHBoxLayout();
    panelRow->setContentsMargins(0, 0, 0, 0);
    panelRow->addStretch(1);

    m_panel = new ElectroPanelWidget(this);
    m_panel->setToggleHandler([this](int index) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(ElectroPanelViewEvents::Toggle),
            {{QString::fromLatin1(ElectroPanelViewEvents::Index), index}}
        });
    });
    panelRow->addWidget(m_panel, 0, Qt::AlignCenter);
    panelRow->addStretch(1);
    root->addLayout(panelRow);
    root->addSpacing(6);

    auto *closeButton = new QToolButton(this);
    closeButton->setObjectName("puzzleClose");
    closeButton->setText(QStringLiteral("▼"));
    closeButton->setToolTip(QStringLiteral("关闭 (Esc)"));
    closeButton->setFixedSize(48, 36);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setAutoRaise(true);
    connect(closeButton, &QToolButton::clicked, this, &PuzzleView::closeRequested);
    root->addWidget(closeButton, 0, Qt::AlignHCenter);
    root->addStretch(1);
}

QWidget *ElectroPanelView::appearanceWidget() const
{
    return m_panel;
}

void ElectroPanelView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(ElectroPanelViewEvents::State)) {
        const int bits = event.payload.value(
            QString::fromLatin1(ElectroPanelViewEvents::Bits), 0).toInt();
        const bool solved = event.payload.value(
            QString::fromLatin1(ElectroPanelViewEvents::Solved), false).toBool();
        if (m_panel != nullptr)
            m_panel->setState(bits, solved);
        return;
    }
    PuzzleView::applyEvent(event);
}
