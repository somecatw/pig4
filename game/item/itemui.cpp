#include "itemui.h"
#include "item.h"
#include "itemdrag.h"

#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QStackedLayout>
#include <QToolButton>
#include <QVBoxLayout>

ItemViewContent::ItemViewContent(QWidget *parent)
    : QWidget(parent)
{
}

QRectF itemImageDrawRect(const QImage &image, const QSize &widgetSize)
{
    if (image.isNull() || widgetSize.isEmpty())
        return {};
    const QSize scaled = image.size().scaled(widgetSize, Qt::KeepAspectRatio);
    return QRectF((widgetSize.width() - scaled.width()) / 2.0,
                  (widgetSize.height() - scaled.height()) / 2.0,
                  scaled.width(), scaled.height());
}

namespace {

// 纯 icon 道具的默认视图：放大显示道具当前图标。
class ItemImageContent : public ItemViewContent
{
public:
    explicit ItemImageContent(QWidget *parent = nullptr)
        : ItemViewContent(parent)
    {
        setFixedSize(420, 420);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }

    void setItemView(Item *item) override
    {
        m_image = item != nullptr ? item->icon() : QImage();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_image.isNull())
            return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(itemImageDrawRect(m_image, size()), m_image);
    }

private:
    QImage m_image;
};

} // namespace

ItemDetailView::ItemDetailView(QWidget *parent)
    : OverlayContent(parent)
{
    setObjectName("itemDetailView");
    setAttribute(Qt::WA_StyledBackground, true);
    setAcceptDrops(true);
    setStyleSheet(
        "QLabel#itemCaption {"
        "  color: #f1f1f3;"
        "  font-size: 17px;"
        "  background: transparent;"
        "}"
        "QToolButton#itemClose {"
        "  background: transparent;"
        "  border: 1px solid rgba(255, 255, 255, 80);"
        "  color: #d8d8d8;"
        "  font-size: 24px;"
        "}"
        "QToolButton#itemClose:hover { color: #ffffff; border-color: #ffffff; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 14, 24, 18);
    root->setSpacing(0);

    auto *topRow = new QHBoxLayout();
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->addStretch(1);
    auto *closeButton = new QToolButton(this);
    closeButton->setObjectName("itemClose");
    closeButton->setText(QStringLiteral("✕"));
    closeButton->setToolTip(QStringLiteral("关闭 (Esc / R)"));
    closeButton->setFixedSize(44, 44);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setAutoRaise(true);
    connect(closeButton, &QToolButton::clicked, this, &ItemDetailView::closeRequested);
    topRow->addWidget(closeButton, 0, Qt::AlignTop);
    root->addLayout(topRow);

    root->addStretch(1);

    auto *centerRow = new QHBoxLayout();
    centerRow->setContentsMargins(0, 0, 0, 0);
    centerRow->addStretch(1);

    m_contentHost = new QWidget(this);
    m_contentLayout = new QStackedLayout(m_contentHost);
    m_contentLayout->setContentsMargins(0, 0, 0, 0);
    m_defaultContent = new ItemImageContent(m_contentHost);
    m_contentLayout->addWidget(m_defaultContent);
    m_contentLayout->setCurrentWidget(m_defaultContent);
    connect(m_defaultContent, &ItemViewContent::captionChanged, this,
            [this](const QString &caption) { m_caption->setText(caption); });
    centerRow->addWidget(m_contentHost, 0, Qt::AlignCenter);

    centerRow->addStretch(1);
    root->addLayout(centerRow);

    root->addStretch(2);

    m_caption = new QLabel(this);
    m_caption->setObjectName("itemCaption");
    m_caption->setTextFormat(Qt::RichText);
    m_caption->setAlignment(Qt::AlignCenter);
    m_caption->setWordWrap(true);
    m_caption->setMinimumHeight(42);
    m_caption->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    root->addWidget(m_caption);

    hide();
}

void ItemDetailView::setItem(Item *item, const QStringList &combinableIds)
{
    m_item = item;
    m_combinableIds.clear();
    for (const QString &id : combinableIds)
        m_combinableIds.insert(id);
    setDropHighlight(false);
    refresh();
}

void ItemDetailView::refresh()
{
    if (m_item == nullptr) {
        m_defaultContent->setItemView(nullptr);
        m_caption->clear();
        return;
    }

    ItemViewContent *content = m_context != nullptr
        ? m_item->view(*m_context, m_contentHost) : nullptr;
    if (content == nullptr)
        content = m_defaultContent;

    if (m_contentLayout->indexOf(content) < 0) {
        content->setParent(m_contentHost);
        m_contentLayout->addWidget(content);
        connect(content, &ItemViewContent::captionChanged, this,
                [this](const QString &caption) { m_caption->setText(caption); });
    }
    m_content = content;
    m_contentLayout->setCurrentWidget(content);
    content->setItemView(m_item);

    QString caption = content->caption();
    if (caption.isEmpty()) {
        caption = m_item->description().isEmpty()
            ? m_item->name() : m_item->description();
    }
    m_caption->setText(caption);
}

void ItemDetailView::clearItem()
{
    m_item = nullptr;
    m_combinableIds.clear();
    setDropHighlight(false);
    m_defaultContent->setItemView(nullptr);
    m_caption->clear();
}

bool ItemDetailView::handleContentKey(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_R && evt->isAutoRepeat())
        return true;
    if (evt->key() == Qt::Key_Escape || evt->key() == Qt::Key_R) {
        emit closeRequested();
        return true;
    }
    return OverlayContent::handleContentKey(evt);
}

bool ItemDetailView::isCompatibleDrag(const QMimeData *mime) const
{
    const QString id = ItemDrag::itemId(mime);
    return !id.isEmpty() && m_combinableIds.contains(id);
}

bool ItemDetailView::overImage(const QPoint &pos) const
{
    return m_contentHost != nullptr && m_contentHost->isVisible()
        && m_contentHost->geometry().contains(pos);
}

void ItemDetailView::setDropHighlight(bool on)
{
    if (m_dropHighlight == on)
        return;
    m_dropHighlight = on;
    m_contentHost->setStyleSheet(on
        ? QStringLiteral("border: 2px solid #ffd15c; background: transparent;")
        : QString());
}

bool ItemDetailView::handleItemDrop(const QString &otherId)
{
    if (otherId.isEmpty() || !m_combinableIds.contains(otherId))
        return false;
    emit combineRequested(otherId);
    return true;
}

void ItemDetailView::dragEnterEvent(QDragEnterEvent *evt)
{
    if (isCompatibleDrag(evt->mimeData())) {
        setDropHighlight(overImage(evt->position().toPoint()));
        evt->setDropAction(Qt::CopyAction);
        evt->accept();
        return;
    }
    evt->ignore();
}

void ItemDetailView::dragMoveEvent(QDragMoveEvent *evt)
{
    if (isCompatibleDrag(evt->mimeData())) {
        setDropHighlight(overImage(evt->position().toPoint()));
        evt->setDropAction(Qt::CopyAction);
        evt->accept();
        return;
    }
    setDropHighlight(false);
    evt->ignore();
}

void ItemDetailView::dragLeaveEvent(QDragLeaveEvent *evt)
{
    setDropHighlight(false);
    evt->accept();
}

void ItemDetailView::dropEvent(QDropEvent *evt)
{
    const QString id = ItemDrag::itemId(evt->mimeData());
    const bool ok = isCompatibleDrag(evt->mimeData())
                 && overImage(evt->position().toPoint());
    setDropHighlight(false);
    if (!ok) {
        evt->ignore();
        return;
    }
    evt->setDropAction(Qt::CopyAction);
    evt->accept();
    handleItemDrop(id);
}
