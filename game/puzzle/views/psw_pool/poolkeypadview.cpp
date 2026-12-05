#include "poolkeypadview.h"

#include "keypad/keypadview.h"
#include "poolart.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <functional>

// 密码器面板本体：负责按键底图和“向左滑开”的动画。按键是盖在
// 底图上的透明 QToolButton，由 PoolKeypadView 创建。
class PoolPanel : public QWidget
{
public:
    explicit PoolPanel(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(PoolArt::PanelSize, PoolArt::PanelSize);
    }

    void setClickHandler(std::function<void()> handler)
    {
        m_clickHandler = std::move(handler);
    }

    void setUnlockFinishedHandler(std::function<void()> handler)
    {
        m_unlockFinishedHandler = std::move(handler);
    }

    void setState(bool unlocked, bool cardTaken)
    {
        m_unlocked = unlocked;
        m_cardTaken = cardTaken;
        m_slideOffset = unlocked ? PoolArt::PanelSize : 0.0;
        updateCursor();
        update();
    }

    bool isUnlocked() const { return m_unlocked; }
    bool isOpen() const
    {
        return m_unlocked && !m_cardTaken && m_animation == nullptr;
    }

    void startUnlock()
    {
        if (m_unlocked)
            return;
        m_unlocked = true;
        m_cardTaken = false;

        if (m_animation != nullptr)
            m_animation->stop();

        m_animation = new QVariantAnimation(this);
        m_animation->setStartValue(0.0);
        m_animation->setEndValue(double(PoolArt::PanelSize));
        m_animation->setDuration(650);
        m_animation->setEasingCurve(QEasingCurve::InOutCubic);
        connect(m_animation, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &value) {
            m_slideOffset = value.toReal();
            update();
        });
        connect(m_animation, &QVariantAnimation::finished, this, [this] {
            m_slideOffset = PoolArt::PanelSize;
            m_animation->deleteLater();
            m_animation = nullptr;
            updateCursor();
            update();
            if (m_unlockFinishedHandler)
                m_unlockFinishedHandler();
        });
        m_animation->start();

        updateCursor();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.drawImage(0, 0, PoolArt::openImage(!m_cardTaken));
        if (m_slideOffset < PoolArt::PanelSize) {
            painter.save();
            painter.translate(-m_slideOffset, 0.0);
            painter.drawImage(0, 0, PoolArt::keypadImage());
            painter.restore();
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        // click 是通用语义事件；当前是否真的能取卡由 puzzle 判断。
        // 滑开动画播放期间先不派发，避免动画还没结束就被关闭。
        if (event->button() == Qt::LeftButton && m_animation == nullptr) {
            if (m_clickHandler)
                m_clickHandler();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

private:
    bool m_unlocked = false;
    bool m_cardTaken = false;
    qreal m_slideOffset = 0.0;
    QVariantAnimation *m_animation = nullptr;
    std::function<void()> m_clickHandler;
    std::function<void()> m_unlockFinishedHandler;

    void updateCursor()
    {
        setCursor(isOpen() ? Qt::PointingHandCursor : Qt::ArrowCursor);
    }
};

PoolKeypadView::PoolKeypadView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName("poolKeypadView");
    setStyleSheet(
        "QToolButton#poolPuzzleKey {"
        "  background: transparent;"
        "  border: none;"
        "}"
        "QToolButton#poolPuzzleKey:hover {"
        "  background: rgba(255, 255, 255, 30);"
        "  border: 2px solid rgba(220, 235, 242, 170);"
        "}"
        "QToolButton#poolPuzzleKey:pressed { background: rgba(0, 0, 0, 90); }"
        "QLabel#poolFeedback {"
        "  color: #b4c0c8;"
        "  font-size: 12px;"
        "  background: transparent;"
        "}"
        "QToolButton#poolClose {"
        "  background: transparent;"
        "  border: none;"
        "  color: #e0e6ea;"
        "  font-size: 26px;"
        "}"
        "QToolButton#poolClose:hover { color: #ffd15c; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *panelRow = new QHBoxLayout();
    panelRow->setContentsMargins(0, 0, 0, 0);
    panelRow->addStretch(1);

    m_panel = new PoolPanel(this);
    m_panel->setClickHandler([this] {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(PoolKeypadViewEvents::Click), {}
        });
    });
    m_panel->setUnlockFinishedHandler([this] { syncAppearance(); });
    for (int i = 0; i < 9; ++i) {
        auto *key = new QToolButton(m_panel);
        key->setObjectName("poolPuzzleKey");
        key->setText(QString());
        key->setAccessibleName(QString::number(i + 1));
        key->setToolButtonStyle(Qt::ToolButtonTextOnly);
        key->setGeometry(PoolArt::keyRect(i));
        key->setFocusPolicy(Qt::NoFocus);
        key->setCursor(Qt::PointingHandCursor);
        connect(key, &QToolButton::clicked, this, [this, i] {
            emit viewEvent(PuzzleViewEvent{
                QString::fromLatin1(KeypadViewEvents::Digit),
                {{QString::fromLatin1(KeypadViewEvents::Value), i + 1}}
            });
        });
        m_keys[i] = key;
    }

    panelRow->addWidget(m_panel, 0, Qt::AlignCenter);
    panelRow->addStretch(1);
    root->addLayout(panelRow);
    root->addSpacing(2);

    m_feedback = new QLabel(this);
    m_feedback->setObjectName("poolFeedback");
    m_feedback->setAlignment(Qt::AlignCenter);
    m_feedback->setFixedHeight(22);
    root->addWidget(m_feedback);
    root->addSpacing(4);

    auto *closeButton = new QToolButton(this);
    closeButton->setObjectName("poolClose");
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

QWidget *PoolKeypadView::appearanceWidget() const
{
    return m_panel;
}

void PoolKeypadView::applyState(bool unlocked, bool cardTaken, bool animate)
{
    for (QToolButton *key : m_keys)
        key->setVisible(!unlocked);

    if (animate && !m_panel->isUnlocked()) {
        setFeedback(QStringLiteral("密码正确。"), 1600);
        m_panel->startUnlock();
        return;
    }
    m_panel->setState(unlocked, cardTaken);
}

void PoolKeypadView::activateKey(int number)
{
    if (number < 1 || number > 9 || !isVisible())
        return;
    QToolButton *key = m_keys[number - 1];
    if (key != nullptr && key->isVisible())
        key->click();
}

void PoolKeypadView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(PoolKeypadViewEvents::SetState)) {
        const bool unlocked = event.payload.value(
            QString::fromLatin1(PoolKeypadViewEvents::Unlocked)).toBool();
        const bool cardTaken = event.payload.value(
            QString::fromLatin1(PoolKeypadViewEvents::CardTaken)).toBool();
        const bool animate = event.payload.value(
            QString::fromLatin1(PoolKeypadViewEvents::Animate)).toBool();
        applyState(unlocked, cardTaken, animate);
        return;
    }

    if (event.type == QLatin1String(KeypadViewEvents::Feedback)) {
        const QString text = event.payload.value(
            QString::fromLatin1(KeypadViewEvents::Text)).toString();
        const int duration = event.payload.value(
            QString::fromLatin1(KeypadViewEvents::DurationMs), 900).toInt();
        setFeedback(text, duration);
        return;
    }

    PuzzleView::applyEvent(event);
}

void PoolKeypadView::keyPressEvent(QKeyEvent *evt)
{
    if (evt->key() >= Qt::Key_1 && evt->key() <= Qt::Key_9) {
        activateKey(evt->key() - Qt::Key_0);
        evt->accept();
        return;
    }
    PuzzleView::keyPressEvent(evt);
}

void PoolKeypadView::setFeedback(const QString &text, int durationMs)
{
    m_feedback->setText(text);
    m_feedbackTimer->stop();
    if (durationMs > 0)
        m_feedbackTimer->start(durationMs);
}
