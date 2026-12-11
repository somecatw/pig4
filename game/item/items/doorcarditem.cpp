#include "doorcarditem.h"

#include "itemicons.h"
#include "itemui.h"

#include <QPainter>

#include <utility>

namespace {

// 门禁卡：卡面沿用 assets/images/door_card.png，编号用浅灰色镜像印在卡上
// （原作就是反着印的，玩家得对着镜子/翻转才能读出来）。
class DoorCardItemContent : public ItemViewContent
{
public:
    explicit DoorCardItemContent(QWidget *parent)
        : ItemViewContent(parent)
    {
        // 和 door_card.png 的 150x239 同比例。
        setFixedSize(264, 420);
    }

    void setItemView(Item *) override
    {
        if (m_image.isNull())
            m_image = ItemIcons::imageIcon(QStringLiteral("door_card.png"));
        update();
    }

    QString caption() const override
    {
        // 空串让外壳使用道具自己的 description（门禁卡/临时门禁卡文案不同）。
        return {};
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_image.isNull())
            return;

        const QRectF target = itemImageDrawRect(m_image, size());
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        painter.drawImage(target, m_image);
        if (target.isEmpty())
            return;

        // 以卡片竖直中线为轴做水平镜像。
        painter.save();
        painter.translate(target.center().x(), 0.0);
        painter.scale(-1.0, 1.0);
        painter.translate(-target.center().x(), 0.0);

        QFont font(QStringLiteral("Consolas"));
        font.setBold(true);
        font.setPixelSize(qMax(12, int(target.height() * 0.075)));
        painter.setFont(font);
        painter.setPen(QColor(0xb4, 0xb4, 0xb4));
        const QRectF textRect(target.left(),
                              target.top() + target.height() * 0.615,
                              target.width(), target.height() * 0.09);
        painter.drawText(textRect, Qt::AlignCenter, QStringLiteral("No.2041"));
        painter.restore();
    }

private:
    QImage m_image;
};

} // namespace

DoorCardItem::DoorCardItem(QString id, QString name, QString description,
                           QImage icon)
    : Item(std::move(id), std::move(name), std::move(description),
           std::move(icon))
{
}

ItemViewContent *DoorCardItem::createView(ItemViewContext &, QWidget *parent)
{
    return new DoorCardItemContent(parent);
}
