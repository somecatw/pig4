#include "doorcarditem.h"

#include "itemicons.h"
#include "itemui.h"

#include <QPainter>

#include <utility>

namespace {

// 原作 49 号卡（Symbol 461/463）。坐标按 150×239 的原卡面计算。
// 直接合成到图标，研究室里的拾取物、背包和放大查看共用这张图。
QImage loopCardFace(const QImage &base)
{
    if (base.isNull())
        return {};
    QImage face(300, 478, QImage::Format_ARGB32_Premultiplied);
    face.fill(Qt::transparent);
    QPainter painter(&face);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.scale(2, 2);
    painter.drawImage(QRectF(0, 0, 150, 239), base);

    const QColor ink(0x99, 0x99, 0x99);
    painter.setPen(QPen(ink, 5));
    painter.drawEllipse(QRectF(26, 49.15, 93.25, 93.25));
    painter.setPen(QPen(ink, 10, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(111.4, 133.45), QPointF(126, 148.05));

    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(31);
    painter.setFont(font);
    painter.setPen(ink);
    painter.drawText(QRectF(27.7, 76.05, 87.87, 44.17), Qt::AlignCenter,
                     QStringLiteral("1,2,2"));
    return face;
}

// 泳池的 20 号卡：编号用浅灰色镜像印在卡上。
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
    if (m_id == QStringLiteral("loop_keycard"))
        m_icon = loopCardFace(m_icon);
}

ItemViewContent *DoorCardItem::createView(ItemViewContext &, QWidget *parent)
{
    if (m_id == QStringLiteral("loop_keycard"))
        return nullptr; // 通用查看界面直接放大已合成的卡面。
    return new DoorCardItemContent(parent);
}
