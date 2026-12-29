#include "savetimeline.h"
#include "inputmode.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsItem>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTabBar>
#include <QToolButton>
#include <QTouchEvent>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>

namespace {

constexpr int kCardW = 172;
constexpr int kCardH = 140;
constexpr int kThumbW = 156;
constexpr int kThumbH = 88;
constexpr int kGapX = 36;
constexpr int kGapY = 30;
constexpr int kMargin = 48;

QDateTime parseIso(const QString &iso)
{
    QDateTime dt = QDateTime::fromString(iso, Qt::ISODateWithMs);
    if (!dt.isValid())
        dt = QDateTime::fromString(iso, Qt::ISODate);
    return dt;
}

QString shortDate(const QString &iso)
{
    const QDateTime dt = parseIso(iso);
    return dt.isValid() ? dt.toString(QStringLiteral("MM-dd HH:mm")) : iso;
}

QString tabTime(const QString &iso)
{
    const QDateTime dt = parseIso(iso);
    return dt.isValid() ? dt.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : iso;
}

QString fullDate(const QString &iso)
{
    const QDateTime dt = parseIso(iso);
    return dt.isValid() ? dt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : iso;
}

QString kindText(const QString &kind)
{
    if (kind == QStringLiteral("root"))
        return QStringLiteral("起点");
    if (kind == QStringLiteral("auto"))
        return QStringLiteral("自动");
    return QStringLiteral("手动");
}

QPen timelineEdgePen(bool highlighted)
{
    QPen pen(highlighted ? QColor(0x6f, 0xd3, 0xff, 205)
                         : QColor(0x3a, 0x3a, 0x44),
             highlighted ? 2.5 : 2.0);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    return pen;
}

QString playtimeText(int seconds)
{
    const int s = qMax(0, seconds);
    return QStringLiteral("%1:%2:%3")
        .arg(s / 3600)
        .arg((s / 60) % 60, 2, 10, QLatin1Char('0'))
        .arg(s % 60, 2, 10, QLatin1Char('0'));
}

QString storageSizeText(quint64 bytes)
{
    constexpr double kb = 1024.0;
    constexpr double mb = kb * 1024.0;
    constexpr double gb = mb * 1024.0;
    if (bytes >= quint64(gb))
        return QString::number(double(bytes) / gb, 'f', 2)
             + QStringLiteral(" GB");
    if (bytes >= quint64(mb))
        return QString::number(double(bytes) / mb, 'f', 1)
             + QStringLiteral(" MB");
    if (bytes >= quint64(kb))
        return QString::number(double(bytes) / kb, 'f', 1)
             + QStringLiteral(" KB");
    return QString::number(bytes) + QStringLiteral(" B");
}

class TimelineNodeItem : public QGraphicsItem
{
public:
    explicit TimelineNodeItem(const SaveNodeInfo &node, bool isHead)
        : m_node(node), m_head(isHead)
    {
        setFlag(QGraphicsItem::ItemIsSelectable, true);
        setCursor(Qt::PointingHandCursor);
    }

    QRectF boundingRect() const override
    {
        return QRectF(0, 0, kCardW, kCardH);
    }

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QRectF card(0, 0, kCardW, kCardH);
        QPainterPath rounded;
        rounded.addRoundedRect(card, 7, 7);
        painter->fillPath(rounded, QColor(0x17, 0x17, 0x1d));

        if (!m_thumb.isNull()) {
            const QRectF thumbRect(8, 8, kThumbW, kThumbH);
            painter->save();
            painter->setClipPath(rounded);
            const QPixmap scaled = m_thumb.scaled(
                QSize(kThumbW, kThumbH), Qt::KeepAspectRatioByExpanding,
                Qt::SmoothTransformation);
            const QRect src((scaled.width() - kThumbW) / 2,
                            (scaled.height() - kThumbH) / 2,
                            kThumbW, kThumbH);
            painter->drawPixmap(thumbRect, scaled, src);
            painter->restore();
        } else {
            const QRectF thumbRect(8, 8, kThumbW, kThumbH);
            painter->fillRect(thumbRect, QColor(0x0e, 0x0e, 0x12));
            if (m_node.kind == QStringLiteral("root")) {
                QFont rootFont;
                rootFont.setPixelSize(15);
                rootFont.setBold(true);
                painter->setFont(rootFont);
                painter->setPen(QColor(0xc9, 0xc9, 0xd2));
                painter->drawText(thumbRect, Qt::AlignCenter,
                                  m_node.label.isEmpty()
                                      ? QStringLiteral("新建游戏")
                                      : m_node.label);
            } else {
                painter->setPen(QColor(0x4a, 0x4a, 0x54));
                QFont font;
                font.setPixelSize(12);
                painter->setFont(font);
                painter->drawText(thumbRect, Qt::AlignCenter,
                                  QStringLiteral("无缩略图"));
            }
        }

        QFont nameFont;
        nameFont.setPixelSize(13);
        nameFont.setBold(true);
        painter->setFont(nameFont);
        painter->setPen(QColor(0xf1, 0xf1, 0xf3));
        const QFontMetrics nameMetrics(nameFont);
        const QString name = m_node.label.isEmpty() ? m_node.room : m_node.label;
        painter->drawText(QRectF(9, 100, kCardW - 18, 18),
                          Qt::AlignLeft | Qt::AlignVCenter,
                          nameMetrics.elidedText(name, Qt::ElideRight, kCardW - 18));

        QFont metaFont;
        metaFont.setPixelSize(10);
        painter->setFont(metaFont);
        painter->setPen(QColor(0x9a, 0x9a, 0xa4));
        painter->drawText(QRectF(9, 118, kCardW - 18, 14),
                          Qt::AlignLeft | Qt::AlignVCenter,
                          shortDate(m_node.createdAt));

        // 类型角标
        QFont badgeFont;
        badgeFont.setPixelSize(9);
        painter->setFont(badgeFont);
        const QString badge = kindText(m_node.kind);
        const QRectF badgeRect(kCardW - 38, 10, 28, 14);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(0, 0, 0, 150));
        painter->drawRoundedRect(badgeRect, 3, 3);
        painter->setPen(QColor(0xd8, 0xd8, 0xdc));
        painter->drawText(badgeRect, Qt::AlignCenter, badge);

        QColor border(0x2e, 0x2e, 0x36);
        qreal width = 1.0;
        if (isSelected()) {
            border = QColor(0x6f, 0xd3, 0xff);
            width = 2.0;
        }
        if (m_head) {
            border = QColor(0xff, 0xd1, 0x5c);
            width = 2.0;
        }
        painter->setPen(QPen(border, width));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(card.adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);
    }

    int nodeId() const { return m_node.id; }

    void setThumbnail(const QPixmap &pixmap) { m_thumb = pixmap; }
    void setOnActivate(std::function<void(int)> fn) { m_onActivate = std::move(fn); }
    void activate() { if (m_onActivate) m_onActivate(m_node.id); }

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override
    {
        if (change == ItemSelectedHasChanged)
            update();
        return QGraphicsItem::itemChange(change, value);
    }

    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (m_onActivate && event->button() == Qt::LeftButton) {
            activate();
            event->accept();
            return;
        }
        QGraphicsItem::mouseDoubleClickEvent(event);
    }

private:
    SaveNodeInfo m_node;
    bool m_head = false;
    QPixmap m_thumb;
    std::function<void(int)> m_onActivate;
};

} // namespace

class TimelineGraphicsView : public QGraphicsView
{
public:
    TimelineGraphicsView(QGraphicsScene *scene, QWidget *parent)
        : QGraphicsView(scene, parent)
    {
        viewport()->setAttribute(Qt::WA_AcceptTouchEvents);
        setRenderHint(QPainter::Antialiasing, true);
        setRenderHint(QPainter::SmoothPixmapTransform, true);
        setBackgroundBrush(QColor(0x0b, 0x0b, 0x0e));
        setFrameShape(QFrame::NoFrame);
        setDragMode(QGraphicsView::NoDrag);
        setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
        setResizeAnchor(QGraphicsView::AnchorViewCenter);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setFocusPolicy(Qt::NoFocus);
        setMouseTracking(true);
    }

    void requestFit(const QRectF &rect)
    {
        m_lastTap.invalidate();
        m_tapping = false;
        m_fitRect = rect;
        if (isVisible() && viewport()->width() > 80) {
            m_fitPending = false;
            fitScene(rect);
        } else {
            m_fitPending = true;
        }
    }

    void fitScene(const QRectF &rect)
    {
        if (rect.isEmpty())
            return;
        fitInView(rect.adjusted(-kMargin, -kMargin, kMargin, kMargin),
                  Qt::KeepAspectRatio);
        if (transform().m11() > 1.0) {
            resetTransform();
            centerOn(rect.center());
        }
        // 长时间线的全览可能比常规缩放下限还小。
        m_minZoom = std::min(0.45, transform().m11());
    }

protected:
    bool viewportEvent(QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::TouchCancel:
            event->accept();
            handleTouch(static_cast<QTouchEvent *>(event));
            return true;
        default:
            return QGraphicsView::viewportEvent(event);
        }
    }

    void wheelEvent(QWheelEvent *event) override
    {
        if (scene() == nullptr) {
            event->ignore();
            return;
        }
        const qreal factor = std::pow(1.15, event->angleDelta().y() / 120.0);
        zoomBy(factor);
        event->accept();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::MiddleButton
            || (event->button() == Qt::LeftButton
                && itemAt(event->position().toPoint()) == nullptr)) {
            m_panning = true;
            m_lastPan = event->position().toPoint();
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        QGraphicsView::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_panning) {
            const QPoint pos = event->position().toPoint();
            const QPoint delta = pos - m_lastPan;
            m_lastPan = pos;
            panBy(delta);
            event->accept();
            return;
        }
        QGraphicsView::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (m_panning
            && (event->button() == Qt::LeftButton
                || event->button() == Qt::MiddleButton)) {
            m_panning = false;
            unsetCursor();
            event->accept();
            return;
        }
        QGraphicsView::mouseReleaseEvent(event);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QGraphicsView::resizeEvent(event);
        if (m_fitPending && !m_fitRect.isEmpty()) {
            m_fitPending = false;
            fitScene(m_fitRect);
        }
    }

private:
    void zoomBy(qreal factor)
    {
        const qreal current = transform().m11();
        const qreal target = std::clamp(current * factor, m_minZoom, 2.2);
        if (!qFuzzyCompare(current, target))
            scale(target / current, target / current);
    }

    void panBy(QPoint delta)
    {
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
    }

    void tap(QPoint pos)
    {
        auto *node = dynamic_cast<TimelineNodeItem *>(itemAt(pos));
        if (node && node->isSelected() && m_lastTap.isValid()
            && m_lastTap.elapsed() < QApplication::doubleClickInterval()
            && (pos - m_lastTapPos).manhattanLength() < QApplication::startDragDistance()) {
            m_lastTap.invalidate();
            node->activate();
            return;
        }
        if (!node || !node->isSelected()) {
            scene()->clearSelection();
            if (node) node->setSelected(true);
        }
        m_lastTapPos = pos;
        m_lastTap.start();
    }

    void handleTouch(const QTouchEvent *event)
    {
        // 在抬手时才判定点击，避免捏合的第一指触发选中或双击读档。
        if (event->type() == QEvent::TouchCancel) {
            m_tapping = false;
            m_lastTap.invalidate();
            return;
        }
        if (event->type() == QEvent::TouchEnd) {
            const bool tapped = m_tapping && event->pointCount() == 1
                && (event->points().first().position() - m_touchCenter).manhattanLength()
                    < QApplication::startDragDistance();
            m_tapping = false;
            if (tapped)
                tap(m_touchCenter.toPoint());
            else
                m_lastTap.invalidate();
            return;
        }

        const QEventPoint *first = nullptr, *second = nullptr;
        bool changed = event->type() == QEvent::TouchBegin;
        for (const auto &point : event->points()) {
            if (point.state() == QEventPoint::State::Released) {
                changed = true;
                continue;
            }
            if (point.state() == QEventPoint::State::Pressed) changed = true;
            if (!first) first = &point;
            else if (!second) second = &point;
            else changed = true;
        }
        if (!first) return;
        const QLineF fingers(first->position(), second ? second->position() : first->position());
        const QPointF center = fingers.center();
        const qreal span = fingers.length();
        if (changed) {
            // 增减手指时只重设基准，捏合结束后可直接用剩下的一指拖动。
            m_tapping = event->type() == QEvent::TouchBegin && !second;
        } else if (second) {
            const QPointF anchor = viewportTransform().inverted().map(m_touchCenter);
            if (m_touchSpan > 1 && span > 1)
                zoomBy(span / m_touchSpan);
            panBy(center.toPoint() - mapFromScene(anchor));
        } else {
            const QPoint delta = center.toPoint() - m_touchCenter.toPoint();
            if (m_tapping && delta.manhattanLength() < QApplication::startDragDistance())
                return;
            m_tapping = false;
            panBy(delta);
        }
        if (!m_tapping) m_lastTap.invalidate();
        m_touchCenter = center;
        m_touchSpan = span;
    }

    qreal m_minZoom = 0.45;
    QPointF m_touchCenter;
    qreal m_touchSpan = 0;
    bool m_tapping = false;
    QElapsedTimer m_lastTap;
    QPoint m_lastTapPos;
    bool m_panning = false;
    QPoint m_lastPan;
    bool m_fitPending = false;
    QRectF m_fitRect;
};

namespace {

// 不用 QMessageBox/QDialog：Android 子 QWindow 触摸坐标会整体偏移，且按钮文案是英文。
class ConfirmMask : public QWidget
{
public:
    ConfirmMask(QWidget *parent, const QString &title, const QString &text,
                bool withCancel, std::function<void(bool)> finishCb)
        : QWidget(parent), m_finishCb(std::move(finishCb))
    {
        setObjectName(QStringLiteral("stConfirmMask"));
        setAttribute(Qt::WA_StyledBackground, true);
        setFocusPolicy(Qt::StrongFocus);

        const bool touch = usesTouchControls();
        const int cardW = touch ? 480 : 360;
        const int padX = touch ? 28 : 20, padY = touch ? 24 : 18;
        const int spacing = touch ? 18 : 12;
        const char *titleSize = touch ? "19px" : "16px";
        const char *textSize = touch ? "16px" : "14px";
        const char *btnMin = touch ? "min-width: 112px; min-height: 40px;"
                                   : "min-width: 88px; min-height: 30px;";
        const char *btnFont = touch ? "font-size: 16px;" : "font-size: 14px;";
        const char *btnPad = touch ? "padding: 6px 20px;" : "padding: 4px 14px;";

        setStyleSheet(QStringLiteral(
            "QWidget#stConfirmMask { background-color: rgba(0, 0, 0, 165); }"
            "QFrame#stConfirmCard { background-color: #16161c; border: 1px solid #3c3c48;"
            "  border-radius: 8px; }"
            "QLabel#stConfirmTitle { color: #f1f1f3; font-size: %1; font-weight: 600; }"
            "QLabel#stConfirmText { color: #d6d6de; font-size: %2; }"
            "QPushButton#stConfirmYes { background: #223022; color: #f0f5f0;"
            "  border: 1px solid #4a7a4a; border-radius: 6px; %3 %4 %5 }"
            "QPushButton#stConfirmYes:hover { background: #2e442e; }"
            "QPushButton#stConfirmNo { background: #1c1c22; color: #eeeeee;"
            "  border: 1px solid #484854; border-radius: 6px; %3 %4 %5 }"
            "QPushButton#stConfirmNo:hover { background: #2c2c36; }")
            .arg(titleSize, textSize, btnMin, btnFont, btnPad));

        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->addStretch(1);
        auto *row = new QHBoxLayout();
        row->addStretch(1);

        auto *card = new QFrame(this);
        card->setObjectName(QStringLiteral("stConfirmCard"));
        card->setFixedWidth(cardW);
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(padX, padY, padX, padY);
        cardLayout->setSpacing(spacing);

        auto *titleLabel = new QLabel(title, card);
        titleLabel->setObjectName(QStringLiteral("stConfirmTitle"));
        cardLayout->addWidget(titleLabel);

        auto *textLabel = new QLabel(text, card);
        textLabel->setObjectName(QStringLiteral("stConfirmText"));
        textLabel->setWordWrap(true);
        cardLayout->addWidget(textLabel);

        auto *btns = new QHBoxLayout();
        btns->setSpacing(14);
        btns->addStretch(1);
        if (withCancel) {
            auto *noBtn = new QPushButton(QStringLiteral("取消"), card);
            noBtn->setObjectName(QStringLiteral("stConfirmNo"));
            noBtn->setCursor(Qt::PointingHandCursor);
            connect(noBtn, &QPushButton::clicked, this, [this] {
                if (m_finishCb) m_finishCb(false);
            });
            btns->addWidget(noBtn);
        }
        auto *okBtn = new QPushButton(QStringLiteral("确认"), card);
        okBtn->setObjectName(QStringLiteral("stConfirmYes"));
        okBtn->setCursor(Qt::PointingHandCursor);
        connect(okBtn, &QPushButton::clicked, this, [this] {
            if (m_finishCb) m_finishCb(true);
        });
        btns->addWidget(okBtn);
        btns->addStretch(1);
        cardLayout->addLayout(btns);

        row->addWidget(card);
        row->addStretch(1);
        outer->addLayout(row);
        outer->addStretch(1);
    }

protected:
    void keyPressEvent(QKeyEvent *evt) override
    {
        if (evt->key() == Qt::Key_Escape) {
            if (!evt->isAutoRepeat() && m_finishCb)
                m_finishCb(false);
            evt->accept();
            return;
        }
        QWidget::keyPressEvent(evt);
    }

    void mousePressEvent(QMouseEvent *evt) override
    {
        evt->accept();
    }

private:
    std::function<void(bool)> m_finishCb;
};

} // namespace

SaveTimelineView::SaveTimelineView(const QString &currentSlotId, bool inGame,
                                   const QDateTime &pendingStartedAt,
                                   QWidget *parent)
    : OverlayContent(parent)
    , m_currentSlot(currentSlotId)
    , m_inGame(inGame)
    , m_pendingStartedAt(pendingStartedAt)
{
    setObjectName(QStringLiteral("saveTimeline"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        "QWidget#saveTimeline { background-color: #0b0b0e; }"
        "QLabel#stTitle { color: #f1f1f3; font-size: 20px; font-weight: 600; }"
        "QLabel#stHint { color: #8a8a94; font-size: 13px; }"
        "QLabel#stPreviewTitle { color: #f1f1f3; font-size: 16px; font-weight: 600; }"
        "QLabel#stPreviewMeta { color: #9a9aa4; font-size: 12px; }"
        "QLabel#stPreviewImage { background: #111116; border: 1px solid #2c2c34; }"
        "QTabBar::tab { background: #181820; color: #b8b8c2;"
        "  padding: 5px 14px; border: 1px solid #2c2c34;"
        "  border-bottom: none; }"
        "QTabBar::tab:selected { background: #263226; color: #ffffff;"
        "  border-color: #4a7a4a; }"
        "QPushButton#stLoad, QPushButton#stSave, QToolButton#stClose {"
        "  background: #181818; color: #eeeeee; border: 1px solid #404040;"
        "  border-radius: 6px; padding: 8px 18px; font-size: 13px; }"
        "QPushButton#stLoad:hover, QPushButton#stSave:hover,"
        "QToolButton#stClose:hover { background: #303030; }"
        "QToolButton#stClose { font-size: 18px; padding: 0; }"
        "QPushButton#stLoad:disabled, QPushButton#stSave:disabled {"
        "  color: #555555; border-color: #2a2a2a; }"
        "QPushButton#stSave { border-color: #4a7a4a; }"
        "QPushButton#stDelete, QPushButton#stDeleteSlot {"
        "  background: #181818; color: #e0a0a0; border: 1px solid #5a3434;"
        "  border-radius: 6px; padding: 8px 18px; font-size: 13px; }"
        "QPushButton#stDeleteSlot { padding: 4px 10px; font-size: 12px; }"
        "QPushButton#stDelete:hover, QPushButton#stDeleteSlot:hover {"
        "  background: #3a2424; }"
        "QPushButton#stDelete:disabled, QPushButton#stDeleteSlot:disabled {"
        "  color: #555555; border-color: #2a2a2a; background: #141414; }"
        "QLabel#stSize { color: #8a8a94; font-size: 12px; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 14);
    root->setSpacing(10);

    auto *top = new QHBoxLayout();
    top->setSpacing(12);
    auto *title = new QLabel(m_inGame ? QStringLiteral("存档 / 读档")
                                      : QStringLiteral("读取进度"), this);
    title->setObjectName(QStringLiteral("stTitle"));
    top->addWidget(title, 0, Qt::AlignVCenter);

    m_slotTabs = new QTabBar(this);
    m_slotTabs->setDrawBase(false);
    m_slotTabs->setExpanding(false);
    m_slotTabs->setFocusPolicy(Qt::NoFocus);
    m_slotTabs->setCursor(Qt::PointingHandCursor);
    top->addWidget(m_slotTabs, 0, Qt::AlignVCenter);

    m_deleteSlotButton = new QPushButton(QStringLiteral("删除时间线"), this);
    m_deleteSlotButton->setObjectName(QStringLiteral("stDeleteSlot"));
    m_deleteSlotButton->setFocusPolicy(Qt::NoFocus);
    m_deleteSlotButton->setCursor(Qt::PointingHandCursor);
    connect(m_deleteSlotButton, &QPushButton::clicked, this,
            [this] { deleteShownSlot(); });
    top->addWidget(m_deleteSlotButton, 0, Qt::AlignVCenter);

    top->addStretch(1);

    m_sizeLabel = new QLabel(this);
    m_sizeLabel->setObjectName(QStringLiteral("stSize"));
    top->addWidget(m_sizeLabel, 0, Qt::AlignVCenter);

    auto *closeButton = new QToolButton(this);
    closeButton->setObjectName(QStringLiteral("stClose"));
    closeButton->setText(QStringLiteral("✕"));
    closeButton->setFixedSize(40, 36);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    connect(closeButton, &QToolButton::clicked, this, &OverlayContent::closeRequested);
    top->addWidget(closeButton, 0, Qt::AlignVCenter);
    root->addLayout(top);

    m_emptyHint = new QLabel(this);
    m_emptyHint->setObjectName(QStringLiteral("stHint"));
    m_emptyHint->setAlignment(Qt::AlignCenter);
    m_emptyHint->hide();
    root->addWidget(m_emptyHint);

    m_scene = new QGraphicsScene(this);
    m_view = new TimelineGraphicsView(m_scene, this);
    root->addWidget(m_view, 1);

    auto *preview = new QWidget(this);
    auto *previewLayout = new QHBoxLayout(preview);
    previewLayout->setContentsMargins(0, 0, 0, 0);
    previewLayout->setSpacing(14);

    m_previewImage = new QLabel(preview);
    m_previewImage->setObjectName(QStringLiteral("stPreviewImage"));
    m_previewImage->setFixedSize(320, 180);
    m_previewImage->setAlignment(Qt::AlignCenter);
    m_previewImage->setText(QStringLiteral("未选择节点"));
    previewLayout->addWidget(m_previewImage, 0, Qt::AlignVCenter);

    auto *previewInfo = new QVBoxLayout();
    previewInfo->setSpacing(6);
    m_previewTitle = new QLabel(preview);
    m_previewTitle->setObjectName(QStringLiteral("stPreviewTitle"));
    m_previewMeta = new QLabel(preview);
    m_previewMeta->setObjectName(QStringLiteral("stPreviewMeta"));
    m_previewMeta->setWordWrap(true);
    previewInfo->addWidget(m_previewTitle);
    previewInfo->addWidget(m_previewMeta);
    previewInfo->addStretch(1);
    previewLayout->addLayout(previewInfo, 1);

    auto *buttons = new QVBoxLayout();
    buttons->setSpacing(8);
    m_loadButton = new QPushButton(QStringLiteral("读取"), preview);
    m_loadButton->setObjectName(QStringLiteral("stLoad"));
    m_loadButton->setFocusPolicy(Qt::NoFocus);
    m_loadButton->setCursor(Qt::PointingHandCursor);
    connect(m_loadButton, &QPushButton::clicked, this, [this] { requestLoad(); });
    m_saveButton = new QPushButton(QStringLiteral("保存当前进度"), preview);
    m_saveButton->setObjectName(QStringLiteral("stSave"));
    m_saveButton->setFocusPolicy(Qt::NoFocus);
    m_saveButton->setCursor(Qt::PointingHandCursor);
    connect(m_saveButton, &QPushButton::clicked, this,
            [this] { emit saveRequested(); });
    m_deleteNodeButton = new QPushButton(QStringLiteral("删除节点"), preview);
    m_deleteNodeButton->setObjectName(QStringLiteral("stDelete"));
    m_deleteNodeButton->setFocusPolicy(Qt::NoFocus);
    m_deleteNodeButton->setCursor(Qt::PointingHandCursor);
    connect(m_deleteNodeButton, &QPushButton::clicked, this,
            [this] { deleteSelectedNode(); });
    buttons->addStretch(1);
    buttons->addWidget(m_loadButton);
    buttons->addWidget(m_saveButton);
    buttons->addWidget(m_deleteNodeButton);
    previewLayout->addLayout(buttons, 0);

    root->addWidget(preview);

    connect(m_scene, &QGraphicsScene::selectionChanged, this, [this] {
        int id = -1;
        for (QGraphicsItem *item : m_scene->selectedItems()) {
            if (auto *node = dynamic_cast<TimelineNodeItem *>(item)) {
                id = node->nodeId();
                break;
            }
        }
        if (id != m_selectedNode) {
            m_selectedNode = id;
            updatePreview();
            updateActions();
        }
        updateEdgeHighlight();
    });

    connect(m_slotTabs, &QTabBar::currentChanged, this, [this](int index) {
        if (index < 0 || index >= m_tabIds.size())
            return;
        openSlot(m_tabIds.at(index));
    });

    reloadSlots();
}

bool SaveTimelineView::handleContentKey(QKeyEvent *evt)
{
    if (m_confirmPanel && evt->key() == Qt::Key_Escape) {
        if (!evt->isAutoRepeat())
            finishConfirm(false);
        return true;
    }
    return OverlayContent::handleContentKey(evt);
}

void SaveTimelineView::resizeEvent(QResizeEvent *evt)
{
    OverlayContent::resizeEvent(evt);
    if (m_confirmPanel)
        m_confirmPanel->setGeometry(rect());
}

void SaveTimelineView::askConfirm(const QString &title, const QString &text,
                                  std::function<void()> onAccept)
{
    if (m_confirmPanel)
        return;
    m_confirmAction = std::move(onAccept);
    auto *mask = new ConfirmMask(this, title, text, true,
                                 [this](bool ok) { finishConfirm(ok); });
    m_confirmPanel = mask;
    mask->setGeometry(rect());
    mask->show();
    mask->raise();
    mask->setFocus(Qt::OtherFocusReason);
}

void SaveTimelineView::showMessage(const QString &title, const QString &text)
{
    if (m_confirmPanel)
        return;
    m_confirmAction = {};
    auto *mask = new ConfirmMask(this, title, text, false,
                                 [this](bool ok) { finishConfirm(ok); });
    m_confirmPanel = mask;
    mask->setGeometry(rect());
    mask->show();
    mask->raise();
    mask->setFocus(Qt::OtherFocusReason);
}

void SaveTimelineView::finishConfirm(bool accepted)
{
    if (!m_confirmPanel)
        return;
    QWidget *panel = m_confirmPanel.data();
    m_confirmPanel = nullptr;
    panel->hide();
    panel->deleteLater();

    auto action = std::move(m_confirmAction);
    m_confirmAction = {};
    setFocus(Qt::OtherFocusReason);
    if (accepted && action)
        action();
}

SaveTimelineView::~SaveTimelineView()
{
    // 场景析构时会逐个 removeItem 并再发 selectionChanged；
    // 那时连线/卡片已在销毁中，断开回调避免悬空访问。
    if (m_scene != nullptr)
        m_scene->disconnect(this);
}

QString SaveTimelineView::slotDisplayName(const SaveSlotInfo &info) const
{
    const QString label = tabTime(info.createdAt);
    return label.isEmpty() ? (info.title.isEmpty() ? info.id : info.title) : label;
}

void SaveTimelineView::refreshStorageSize()
{
    if (m_sizeLabel == nullptr)
        return;
    m_sizeLabel->setText(QStringLiteral("存档占用 %1")
                             .arg(storageSizeText(
                                 SaveSlotStore::savesFolderBytes())));
}

void SaveTimelineView::reloadSlots()
{
    refreshStorageSize();
    QString error;
    QSignalBlocker blocker(m_slotTabs);
    while (m_slotTabs->count() > 0)
        m_slotTabs->removeTab(0);
    m_slots.clear();
    m_tabIds.clear();
    m_store.listSlots(&m_slots, &error);

    if (m_pendingStartedAt.isValid()) {
        m_tabIds.append(QString());
        m_slotTabs->addTab(tabTime(m_pendingStartedAt.toString(Qt::ISODateWithMs)));
    }
    for (const SaveSlotInfo &info : m_slots) {
        m_tabIds.append(info.id);
        m_slotTabs->addTab(slotDisplayName(info));
    }

    if (m_tabIds.isEmpty()) {
        m_showingPending = false;
        openSlot(QString());
        return;
    }

    int index = 0;
    for (int i = 0; i < m_tabIds.size(); ++i) {
        if (!m_tabIds.at(i).isEmpty() && m_tabIds.at(i) == m_currentSlot) {
            index = i;
            break;
        }
    }
    m_slotTabs->setCurrentIndex(index);
    openSlot(m_tabIds.at(index));
}

void SaveTimelineView::openSlot(const QString &slotId)
{
    m_selectedNode = -1;
    m_shownSlot = slotId;
    m_showingPending = slotId.isEmpty() && m_pendingStartedAt.isValid();
    m_data = {};

    if (m_showingPending) {
        const QString iso = m_pendingStartedAt.toString(Qt::ISODateWithMs);
        SaveNodeInfo node;
        node.id = 1;
        node.parent = -1;
        node.kind = QStringLiteral("root");
        node.createdAt = iso;
        node.playtime = 0;
        node.label = QStringLiteral("新建游戏");
        m_data.nodes.append(node);
        m_data.info.createdAt = iso;
        m_data.info.lastPlayedAt = iso;
        m_data.info.title = node.label;
        m_data.info.head = 1;
        m_data.info.nodeCount = 1;
    } else if (!slotId.isEmpty()) {
        QString error;
        if (!m_store.loadSlot(slotId, &m_data, &error)) {
            m_emptyHint->setText(error);
            m_emptyHint->show();
        }
    }
    rebuildScene();
    updatePreview();
    updateActions();
}

void SaveTimelineView::rebuildScene()
{
    // clear() 会因移除选中项再发 selectionChanged；此回调不能摸正在销毁的图元。
    {
        const QSignalBlocker blocker(m_scene);
        m_scene->clear();
        m_edges.clear();
        m_selectedNode = -1;
    }

    if (m_data.nodes.isEmpty()) {
        m_emptyHint->setText(m_inGame
            ? QStringLiteral("还没有存档。保存会把当前进度创建为新的时间线。")
            : QStringLiteral("还没有存档。"));
        m_emptyHint->show();
        m_view->requestFit(QRectF(-200, -120, 400, 240));
        return;
    }
    m_emptyHint->hide();

    QHash<int, SaveNodeInfo> byId;
    QHash<int, QList<int>> children;
    QList<int> ids;
    for (const SaveNodeInfo &node : m_data.nodes) {
        byId.insert(node.id, node);
        ids.push_back(node.id);
    }
    std::sort(ids.begin(), ids.end());
    for (int id : ids) {
        const SaveNodeInfo node = byId.value(id);
        if (node.parent != -1)
            children[node.parent].append(id);
    }

    // DFS 先序分配行号：第一个子节点继承父行，其余子节点在上一棵子树整体
    // 之后取新行，保证每个子树占用连续行段，分支之间不会交错。
    QHash<int, QPointF> positions;
    int nextLane = 1;
    std::function<void(int, int, int)> place = [&](int id, int depth, int lane) {
        positions.insert(id, QPointF(kMargin + depth * (kCardW + kGapX),
                                     kMargin + lane * (kCardH + kGapY)));
        const QList<int> kids = children.value(id);
        for (int i = 0; i < kids.size(); ++i) {
            const int childLane = i == 0 ? lane : nextLane++;
            place(kids.at(i), depth + 1, childLane);
        }
    };
    bool firstRoot = true;
    for (int id : ids) {
        const SaveNodeInfo node = byId.value(id);
        if (node.parent != -1)
            continue;
        place(id, 0, firstRoot ? 0 : nextLane++);
        firstRoot = false;
    }

    // 先画连线，再画卡片；选中节点的父连线在 updateEdgeHighlight 里换笔。
    for (int id : ids) {
        const SaveNodeInfo node = byId.value(id);
        if (node.parent == -1 || !positions.contains(node.parent))
            continue;
        const QPointF p = positions.value(node.parent);
        const QPointF c = positions.value(id);
        const QPointF start(p.x() + kCardW, p.y() + kCardH * 0.5);
        const QPointF end(c.x(), c.y() + kCardH * 0.5);
        QPainterPath path(start);
        if (qAbs(start.y() - end.y()) < 0.5) {
            path.lineTo(end);
        } else {
            const qreal midX = (start.x() + end.x()) * 0.5;
            path.lineTo(midX, start.y());
            path.lineTo(midX, end.y());
            path.lineTo(end);
        }
        QGraphicsPathItem *edge = m_scene->addPath(path, timelineEdgePen(false));
        edge->setZValue(0);
        m_edges.insert(id, edge);
    }

    const QString slotDir = SaveSlotStore::slotDirectory(m_shownSlot);
    for (int id : ids) {
        const SaveNodeInfo node = byId.value(id);
        auto *item = new TimelineNodeItem(node, m_inGame && id == m_data.info.head);
        if (!node.thumb.isEmpty()) {
            QPixmap pixmap(QDir(slotDir).filePath(node.thumb));
            if (!pixmap.isNull())
                item->setThumbnail(pixmap);
        }
        item->setOnActivate([this](int nodeId) {
            selectNode(nodeId);
            requestLoad();
        });
        item->setPos(positions.value(id));
        item->setZValue(1);
        item->setToolTip((node.label.isEmpty() ? node.room : node.label)
                         + QStringLiteral("\n") + fullDate(node.createdAt));
        m_scene->addItem(item);
    }

    m_scene->setSceneRect(m_scene->itemsBoundingRect());
    m_view->requestFit(m_scene->sceneRect());

    // 游戏内默认选中 head，方便直接查看/读取；标题页没有“当前节点”，不预选。
    if (m_inGame)
        selectNode(m_data.info.head);
}

void SaveTimelineView::selectNode(int nodeId)
{
    m_scene->clearSelection();
    for (QGraphicsItem *item : m_scene->items()) {
        if (auto *node = dynamic_cast<TimelineNodeItem *>(item)) {
            if (node->nodeId() == nodeId) {
                node->setSelected(true);
                m_view->ensureVisible(node, 60, 60);
                break;
            }
        }
    }
}

void SaveTimelineView::updatePreview()
{
    if (m_selectedNode < 0) {
        m_previewImage->setPixmap(QPixmap());
        m_previewImage->setText(QStringLiteral("未选择节点"));
        m_previewTitle->clear();
        m_previewMeta->clear();
        return;
    }

    SaveNodeInfo node;
    for (const SaveNodeInfo &candidate : m_data.nodes) {
        if (candidate.id == m_selectedNode) {
            node = candidate;
            break;
        }
    }

    const QString slotDir = SaveSlotStore::slotDirectory(m_shownSlot);
    QPixmap pixmap(node.thumb.isEmpty()
        ? QString() : QDir(slotDir).filePath(node.thumb));
    if (pixmap.isNull()) {
        m_previewImage->setPixmap(QPixmap());
        m_previewImage->setText(QStringLiteral("无缩略图"));
    } else {
        m_previewImage->setPixmap(pixmap.scaled(
            m_previewImage->size(), Qt::KeepAspectRatio,
            Qt::SmoothTransformation));
    }

    m_previewTitle->setText(node.label.isEmpty() ? node.room : node.label);
    QString kind = kindText(node.kind);
    if (node.kind != QStringLiteral("root"))
        kind += QStringLiteral("保存");
    if (m_inGame && node.id == m_data.info.head)
        kind += QStringLiteral("（当前节点）");
    m_previewMeta->setText(QStringLiteral("保存时间    %1\n%2\n游戏时长    %3")
                               .arg(fullDate(node.createdAt), kind, playtimeText(node.playtime)));
}

void SaveTimelineView::updateEdgeHighlight()
{
    for (auto it = m_edges.constBegin(); it != m_edges.constEnd(); ++it)
        it.value()->setPen(timelineEdgePen(it.key() == m_selectedNode));
}

void SaveTimelineView::updateActions()
{
    const bool currentTimeline = m_showingPending
        || (!m_currentSlot.isEmpty() && m_shownSlot == m_currentSlot);
    const bool canSave = m_inGame && currentTimeline;
    m_saveButton->setVisible(m_inGame);
    m_saveButton->setEnabled(canSave);
    m_saveButton->setToolTip(canSave
        ? (m_showingPending
               ? QStringLiteral("保存会把当前进度写入这条时间线")
               : QStringLiteral("把当前进度追加到这条时间线"))
        : QStringLiteral("只能保存到当前时间线"));
    m_loadButton->setEnabled(m_selectedNode >= 0
                             && (m_showingPending || !m_shownSlot.isEmpty()));

    bool deletableNode = false;
    if (!m_showingPending && !m_shownSlot.isEmpty() && m_selectedNode >= 0) {
        for (const SaveNodeInfo &node : m_data.nodes) {
            if (node.id == m_selectedNode) {
                deletableNode = node.parent != -1;
                break;
            }
        }
    }
    m_deleteNodeButton->setEnabled(deletableNode);

    const bool canDeleteSlot = !m_shownSlot.isEmpty()
        && !(m_inGame && m_shownSlot == m_currentSlot);
    m_deleteSlotButton->setEnabled(canDeleteSlot);
    m_deleteSlotButton->setToolTip(canDeleteSlot
        ? QStringLiteral("删除整条时间线")
        : QStringLiteral("正在游玩的时间线不能删除"));
}

void SaveTimelineView::requestLoad()
{
    if (m_selectedNode < 0)
        return;
    if (!m_showingPending && m_shownSlot.isEmpty())
        return;
    const QString slotId = m_shownSlot;
    const int nodeId = m_selectedNode;
    if (m_inGame) {
        askConfirm(QStringLiteral("读取存档"),
                   QStringLiteral("读取这个节点？当前还没保存的进度会丢失。"),
                   [this, slotId, nodeId] { emit loadRequested(slotId, nodeId); });
        return;
    }
    emit loadRequested(slotId, nodeId);
}

void SaveTimelineView::deleteSelectedNode()
{
    if (m_showingPending || m_shownSlot.isEmpty() || m_selectedNode < 0)
        return;

    SaveNodeInfo target;
    bool found = false;
    for (const SaveNodeInfo &node : m_data.nodes) {
        if (node.id == m_selectedNode) {
            target = node;
            found = true;
            break;
        }
    }
    if (!found || target.parent == -1)
        return;

    const QString slotId = m_shownSlot;
    const int parentId = target.parent;
    const int nodeId = target.id;
    askConfirm(QStringLiteral("删除节点"),
               QStringLiteral("删除这个存档点？删除后无法恢复。"),
               [this, slotId, nodeId, parentId] {
        QString error;
        if (!m_store.deleteNode(slotId, nodeId, &error)) {
            showMessage(QStringLiteral("删除失败"), error);
            return;
        }

        emit storageChanged();
        refreshStorageSize();

        openSlot(slotId);
        selectNode(parentId);
    });
}

void SaveTimelineView::deleteShownSlot()
{
    if (m_shownSlot.isEmpty())
        return;
    if (m_inGame && m_shownSlot == m_currentSlot)
        return;

    const QString slotId = m_shownSlot;
    const int nodeCount = m_data.nodes.size();
    askConfirm(QStringLiteral("删除时间线"),
               QStringLiteral("删除整条时间线？%1 个存档点都会消失，无法恢复。")
                   .arg(nodeCount),
               [this, slotId] {
        QString error;
        if (!m_store.deleteSlot(slotId, &error)) {
            showMessage(QStringLiteral("删除失败"), error);
            return;
        }

        emit storageChanged();
        m_shownSlot.clear();
        m_showingPending = false;
        m_data = {};
        reloadSlots();
    });
}
