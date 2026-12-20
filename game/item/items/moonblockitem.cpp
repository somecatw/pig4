#include "moonblockitem.h"

#include "dynamiccodes.h"
#include "itemicons.h"
#include "itemui.h"

#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <utility>

namespace {

// 月亮积木：正面点一下翻到背面，背面再点一下翻回来。
class MoonBlockItemContent : public ItemViewContent
{
public:
    explicit MoonBlockItemContent(ItemViewContext *context, QWidget *parent)
        : ItemViewContent(parent)
        , m_ctx(context)
    {
        setFixedSize(420, 420);
        setCursor(Qt::PointingHandCursor);
    }

    void setItemView(Item *) override
    {
        m_back = false;
        ensureImages();
        update();
    }

    QString caption() const override
    {
        return m_back ? QStringLiteral("积木背面还有一串数字。")
                      : QStringLiteral("一块月亮形状的积木。");
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        ensureImages();
        const QImage &image = m_back ? m_backImage : m_frontImage;
        if (image.isNull())
            return;

        const QRectF target = itemImageDrawRect(image, size());
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(target, image);

        const DynamicCodeRegistry *codes = m_ctx != nullptr ? m_ctx->dynamicCodes : nullptr;
        const QString code = codes != nullptr
            ? codes->code(QStringLiteral("moon_303"), QStringLiteral("9132"))
            : QStringLiteral("9132");
        if (m_back && !code.isEmpty()) {
            painter.save();
            // 原图中的数字位于月牙中段，逆时针旋转 90° 竖排印在灰色底面上。
            const QPointF center(target.left() + target.width() * 0.295,
                                 target.top() + target.height() * 0.50);
            painter.translate(center);
            painter.rotate(-90.0);
            QFont font(QStringLiteral("Times New Roman"));
            font.setBold(true);
            font.setPixelSize(qMax(14, int(target.height() * 0.135)));
            painter.setFont(font);
            painter.setPen(QColor(34, 24, 20));
            const QRectF textBox(-target.height() * 0.30,
                                 -target.width() * 0.12,
                                 target.height() * 0.60,
                                 target.width() * 0.24);
            painter.drawText(textBox, Qt::AlignCenter, code);
            painter.restore();
        }
    }

    void mousePressEvent(QMouseEvent *evt) override
    {
        if (evt->button() == Qt::LeftButton) {
            const QImage &image = m_back ? m_backImage : m_frontImage;
            const QRectF target = itemImageDrawRect(image, size());
            if (!image.isNull() && target.contains(evt->position())) {
                const qreal u = (evt->position().x() - target.x()) / target.width();
                const qreal v = (evt->position().y() - target.y()) / target.height();
                const int ix = qBound(0, int(u * image.width()), image.width() - 1);
                const int iy = qBound(0, int(v * image.height()), image.height() - 1);
                if (qAlpha(image.pixel(ix, iy)) > 20) {
                    m_back = !m_back;
                    if (m_back && m_ctx && m_ctx->publishEvent)
                        m_ctx->publishEvent(QStringLiteral("moon_block.flipped"));
                    update();
                    emit captionChanged(caption());
                }
            }
        }
        evt->accept();
    }

private:
    bool m_loaded = false;
    bool m_back = false;
    ItemViewContext *m_ctx = nullptr;
    QImage m_frontImage;
    QImage m_backImage;

    void ensureImages()
    {
        if (m_loaded)
            return;
        m_loaded = true;
        m_frontImage = ItemIcons::imageIcon(QStringLiteral("moon.png"));
        // 背面采用纯程序化月牙，避免原图写死数字的擦除残影。
        constexpr int S = 420;
        m_backImage = QImage(S, S, QImage::Format_ARGB32);
        m_backImage.fill(Qt::transparent);
        QPainter p(&m_backImage);
        p.setRenderHint(QPainter::Antialiasing, true);

        QPainterPath outer;
        outer.addEllipse(QPointF(S * 0.48, S * 0.50), S * 0.36, S * 0.36);
        QPainterPath inner;
        inner.addEllipse(QPointF(S * 0.72, S * 0.43), S * 0.31, S * 0.32);
        const QPainterPath crescent = outer.subtracted(inner);

        QLinearGradient fillGrad(QPointF(S * 0.14, S * 0.18), QPointF(S * 0.65, S * 0.84));
        fillGrad.setColorAt(0.0, QColor(0xc8, 0xc8, 0xcc));
        fillGrad.setColorAt(0.55, QColor(0xb6, 0xb6, 0xbc));
        fillGrad.setColorAt(1.0, QColor(0xa6, 0xa6, 0xae));
        p.setPen(QPen(QColor(0x5c, 0x5c, 0x62), 6.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(fillGrad);
        p.drawPath(crescent);
    }
};

} // namespace

MoonBlockItem::MoonBlockItem(QString id, QString name, QString description,
                             QImage icon)
    : Item(std::move(id), std::move(name), std::move(description),
           std::move(icon))
{
}

ItemViewContent *MoonBlockItem::createView(ItemViewContext &context,
                                           QWidget *parent)
{
    return new MoonBlockItemContent(&context, parent);
}
