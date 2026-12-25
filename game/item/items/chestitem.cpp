#include "chestitem.h"

#include "itemicons.h"
#include "itemui.h"

#include <QMouseEvent>
#include <QPainter>

#include <utility>

namespace {

class ChestItemContent : public ItemViewContent
{
public:
    ChestItemContent(ChestItem *item, ItemViewContext *context, QWidget *parent)
        : ItemViewContent(parent)
        , m_item(item)
        , m_ctx(context)
    {
        setFixedSize(420, 420);
        setCursor(Qt::PointingHandCursor);
    }

    void setItemView(Item *) override { update(); }

    QString caption() const override
    {
        return m_item->description();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_item == nullptr)
            return;
        const QImage image = m_item->icon();
        if (image.isNull())
            return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(itemImageDrawRect(image, size()), image);
    }

    void mousePressEvent(QMouseEvent *evt) override
    {
        evt->accept();
        if (evt->button() != Qt::LeftButton || !m_ctx->selectedItemId
            || m_ctx->selectedItemId() != m_item->unlockWith()
            || !m_ctx->hasItem || !m_ctx->hasItem(m_item->id())
            || !m_ctx->hasItem(m_item->unlockWith())
            || !m_ctx->consumeItem || !m_ctx->grantItem)
            return;

        const QString giftName = itemName(m_item->gives());
        m_ctx->consumeItem(m_item->unlockWith());
        m_ctx->consumeItem(m_item->id());
        m_ctx->grantItem(m_item->gives());
        if (m_ctx->publishEvent)
            m_ctx->publishEvent(QStringLiteral("chest.opened"));
        // 先关查看界面，提示条才会露出来。
        if (m_ctx->closeView)
            m_ctx->closeView();
        notice(QStringLiteral("得到") + giftName + QStringLiteral("。"));
    }

private:
    ChestItem *m_item = nullptr;
    ItemViewContext *m_ctx = nullptr;

    QString itemName(const QString &id) const
    {
        if (m_ctx != nullptr && m_ctx->itemName) {
            const QString name = m_ctx->itemName(id);
            if (!name.isEmpty())
                return name;
        }
        return id;
    }

    void notice(const QString &text) const
    {
        if (m_ctx != nullptr && m_ctx->showNotice)
            m_ctx->showNotice(text, 2200);
    }
};

} // namespace

ChestItem::ChestItem(QString id, QString name, QString description, QImage icon,
                     QString unlockWith, QString gives)
    : Item(std::move(id), std::move(name), std::move(description),
           std::move(icon))
    , m_unlockWith(std::move(unlockWith))
    , m_gives(std::move(gives))
{
}

ItemViewContent *ChestItem::createView(ItemViewContext &context, QWidget *parent)
{
    return new ChestItemContent(this, &context, parent);
}
