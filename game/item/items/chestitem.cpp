#include "chestitem.h"

#include "itemicons.h"
#include "itemui.h"

#include <QMouseEvent>
#include <QPainter>

#include <utility>

namespace {

// 原版 _33_Box：选中金质小钥匙点击 → 扣钥匙、开箱；再点 → 扣宝箱、给日记本。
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
        if (m_item == nullptr || !m_item->opened()) {
            // 未打开时用道具表里的描述，区分金色锁孔和金币凹槽两种宝箱。
            const QString description = m_item != nullptr
                ? m_item->description() : QString();
            return description.isEmpty()
                ? QStringLiteral("一个宝箱，带有金色锁孔。")
                : description;
        }
        return QStringLiteral("使用") + unlockName() + QStringLiteral("打开了宝箱。");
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
        if (evt->button() != Qt::LeftButton || m_item == nullptr || m_ctx == nullptr) {
            evt->accept();
            return;
        }

        if (!m_item->opened()) {
            // 原版没选对钥匙时点击无反应；说明文字已经提示了金色锁孔。
            const QString selected = m_ctx->selectedItemId ? m_ctx->selectedItemId() : QString();
            if (selected != m_item->unlockWith()) {
                evt->accept();
                return;
            }
            if (m_ctx->consumeItem)
                m_ctx->consumeItem(m_item->unlockWith());
            m_item->setOpened(true);
            emit captionChanged(caption());
            if (m_ctx->inventoryChanged)
                m_ctx->inventoryChanged();
            if (m_ctx->publishEvent)
                m_ctx->publishEvent(QStringLiteral("chest.opened"));
            update();
            evt->accept();
            return;
        }

        const QString giftName = itemName(m_item->gives());
        if (m_ctx->consumeItem)
            m_ctx->consumeItem(m_item->id());
        if (m_ctx->grantItem)
            m_ctx->grantItem(m_item->gives());
        // 先关查看界面，提示条才会露出来。
        if (m_ctx->closeView)
            m_ctx->closeView();
        notice(QStringLiteral("得到") + giftName + QStringLiteral("。"));
        evt->accept();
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

    QString unlockName() const
    {
        return m_item != nullptr ? itemName(m_item->unlockWith())
                                 : QStringLiteral("钥匙");
    }

    void notice(const QString &text) const
    {
        if (m_ctx != nullptr && m_ctx->showNotice)
            m_ctx->showNotice(text, 2200);
    }
};

} // namespace

ChestItem::ChestItem(QString id, QString name, QString description, QImage icon,
                     QImage openIcon, QString unlockWith, QString gives)
    : Item(std::move(id), std::move(name), std::move(description),
           std::move(icon))
    , m_openIcon(std::move(openIcon))
    , m_unlockWith(std::move(unlockWith))
    , m_gives(std::move(gives))
{
}

ItemViewContent *ChestItem::createView(ItemViewContext &context, QWidget *parent)
{
    return new ChestItemContent(this, &context, parent);
}
