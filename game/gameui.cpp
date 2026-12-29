#include "gameui.h"
#include "inputmode.h"
#include "dialoguepanel.h"
#include "inventorywidget.h"
#include "map/minimapwidget.h"

#include <QApplication>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <algorithm>

AutoSaveBanner::AutoSaveBanner(QWidget *parent)
    : QWidget(parent), m_animation(new QVariantAnimation(this))
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    // 原作 sl.AutoSave：50 ms 滑入，保持 800 ms，最后 100 ms 淡出。
    m_animation->setDuration(950);
    m_animation->setStartValue(0);
    m_animation->setEndValue(950);
    connect(m_animation, &QVariantAnimation::valueChanged, this, [this] { update(); });
    connect(m_animation, &QVariantAnimation::finished, this, &QWidget::hide);
}

void AutoSaveBanner::play()
{
    const qreal scale = parentWidget()->height() / 450.0;
    setGeometry(0, qRound(80 * scale), qRound(138 * scale), qRound(20 * scale));
    m_animation->stop();
    m_animation->start();
    show();
    raise();
}

void AutoSaveBanner::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int ms = m_animation->currentTime();
    p.setOpacity(std::min(1.0, (950 - ms) / 100.0));
    p.scale(width() / 138.0, height() / 20.0);
    p.translate(std::min(0, ms * 2 - 100), 0);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);
    p.drawPolygon(QPolygonF{{0, 0}, {137.3, 0}, {117.3, 20}, {0, 20}});
    QFont f = font();
    f.setPixelSize(12);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(QRectF(0, 0, 117, 20), Qt::AlignCenter, QStringLiteral("Auto saved."));
}

DialogueBar::DialogueBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("dialogueBar");
    setAttribute(Qt::WA_StyledBackground, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto *layout = new QHBoxLayout(this);
    // 与 StoryView 的左右边距和底部边距对齐。
    layout->setContentsMargins(20, 0, 20, 4);
    layout->setSpacing(0);

    m_panel = new DialoguePanel(this);
    m_panel->setMaximumHeight(166);
    m_panel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    layout->addWidget(m_panel);

    m_hideTimer = new QTimer(this);
    m_hideTimer->setSingleShot(true);
    connect(m_hideTimer, &QTimer::timeout, this, &DialogueBar::clearLine);

    hide();
}

void DialogueBar::showLine(const QString &speaker, const QString &text, int durationMs)
{
    if (text.isEmpty()) {
        clearLine();
        return;
    }

    m_panel->setMinimumHeight(m_panel->maximumHeight());
    m_waiting = durationMs <= 0;
    m_panel->setLine(speaker, text,
                     m_waiting ? QStringLiteral("▼") : QString());

    m_hideTimer->stop();
    if (durationMs > 0)
        m_hideTimer->start(durationMs);

    show();
    raise();
    updateGeometry();
}

void DialogueBar::showNotice(const QString &text, int durationMs, bool compact)
{
    showLine(QString(), text, durationMs);
    // 机关仍在操作时让布局按文字高度收起提示，避免挡住面板下方的按钮。
    if (compact)
        m_panel->setMinimumHeight(0);
}

void DialogueBar::clearLine()
{
    m_hideTimer->stop();
    m_waiting = false;
    m_panel->clearLine();
    hide();
}

bool DialogueBar::advance()
{
    if (!isVisible())
        return false;
    if (!m_waiting)
        return false;
    clearLine();
    return true;
}

DebugOverlay::DebugOverlay(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("debugOverlay");
    setAttribute(Qt::WA_StyledBackground, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFocusPolicy(Qt::NoFocus);

    setStyleSheet(
        "QWidget#debugOverlay {"
        "  background-color: rgba(0, 0, 0, 165);"
        "  border: 1px solid rgba(255, 255, 255, 22);"
        "}"
        "QLabel {"
        "  color: #f4f4f4;"
        "  background: transparent;"
        "  font-family: 'Consolas', 'Courier New', monospace;"
        "  font-size: 10px;"
        "}");

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 7, 12, 7);
    layout->setSpacing(26);

    m_left = new QLabel(this);
    m_left->setTextFormat(Qt::PlainText);
    m_left->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_left->setTextInteractionFlags(Qt::NoTextInteraction);

    m_right = new QLabel(this);
    m_right->setTextFormat(Qt::PlainText);
    m_right->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_right->setTextInteractionFlags(Qt::NoTextInteraction);

    layout->addWidget(m_left, 0, Qt::AlignTop);
    layout->addWidget(m_right, 0, Qt::AlignTop);

    hide();
}

void DebugOverlay::setColumns(const QString &left, const QString &right)
{
    m_left->setText(left);
    m_right->setText(right);
    layout()->activate();
    adjustSize();
}

GameSidebar::GameSidebar(ItemDatabase &items, QWidget *parent)
    : QWidget(parent)
{
    setObjectName("gameSidebar");
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(216);
    setStyleSheet(
        "QWidget#gameSidebar { background-color: #151518; }"
        "QWidget#miniMap { background-color: #0b0b0e; border: 1px solid #2e2e35; }"
        "QLabel#mapLabel { color: #4b4b55; font-size: 10px; letter-spacing: 2px; }"
        "QLabel#pageTab { background-color: #2b2b31; color: #a8a8b0;"
        "  font-size: 11px; border: 1px solid #202025; }"
        "QLabel#pageTab[pageCurrent=\"true\"] { background-color: #4a4a52; color: #ffffff; }"
        "QLabel#itemName { color: #e6e6ec; font-size: 11px; }"
        "QLabel#invHint { color: #6f6f78; font-size: 10px; }"
        "QToolButton[invSlot=\"true\"] {"
        "  background-color: #202025; border: 1px solid #34343c; border-radius: 3px;"
        "}"
        "QToolButton[invSlot=\"true\"][selected=\"true\"] {"
        "  background-color: #2b2920; border: 2px solid #ffd15c;"
        "}");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    auto *map = new QWidget(this);
    map->setObjectName("miniMap");
    map->setAttribute(Qt::WA_StyledBackground, true);
    map->setFixedHeight(96);
    auto *mapLayout = new QVBoxLayout(map);
    mapLayout->setContentsMargins(1, 1, 1, 1);
    mapLayout->setSpacing(0);
    m_miniMap = new MiniMapWidget(map);
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
    if (usesTouchControls())
        m_miniMap->installEventFilter(this);
#endif
    mapLayout->addWidget(m_miniMap);
    root->addWidget(map);

    m_inventory = new InventoryWidget(items, this);
    root->addWidget(m_inventory, 1);
}

bool GameSidebar::eventFilter(QObject *watched, QEvent *event)
{
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
    if (watched == m_miniMap) {
        if (event->type() == QEvent::MouseButtonPress)
            return true;
        if (event->type() == QEvent::MouseButtonRelease) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton && m_miniMap->rect().contains(mouse->pos()))
                emit mapRequested();
            return true;
        }
    }
#endif
    return QWidget::eventFilter(watched, event);
}

void GameSidebar::bindMiniMap(RoomManager *roomManager,
                              Camera *camera,
                              const MapState *state)
{
    if (m_miniMap != nullptr)
        m_miniMap->bind(roomManager, camera, state);
}

void GameSidebar::refreshMiniMap()
{
    if (m_miniMap != nullptr)
        m_miniMap->refresh();
}
