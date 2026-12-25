#include "paperitem.h"

#include "dynamiccodes.h"
#include "itemicons.h"
#include "itemui.h"

#include <QMouseEvent>
#include <QPainter>

#include <utility>

namespace {

// 道具 48，按原作元件 460 的图层合成。正面的迷宫和四色数字保留原方向。
class BloodPaperContent final : public ItemViewContent
{
public:
    explicit BloodPaperContent(QWidget *parent) : ItemViewContent(parent)
    {
        setFixedSize(554, 388);
        setCursor(Qt::PointingHandCursor);
    }

    void setItemView(Item *item) override
    {
        m_front = item->icon();
        m_flipped = false;
        update();
    }

    QString caption() const override
    {
        return m_flipped ? QStringLiteral("纸片的背面。") : QStringLiteral("一张带血的纸片。");
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(rect(), m_flipped ? m_back : m_front);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        m_flipped = !m_flipped;
        update();
        emit captionChanged(caption());
    }

private:
    QImage m_front;
    const QImage m_back = ItemIcons::imageIcon("blood_paper_back.png");
    bool m_flipped = false;
};

// 纸团：初始 fold，点一下展开；展开后叠上沾水前/沾水后的红色图案。
class PaperItemContent : public ItemViewContent
{
public:
    PaperItemContent(bool wet, ItemViewContext *context, QWidget *parent)
        : ItemViewContent(parent)
        , m_wet(wet)
        , m_unfolded(wet)
        , m_ctx(context)
    {
        setFixedSize(420, 420);
        setCursor(wet ? Qt::ArrowCursor : Qt::PointingHandCursor);
    }

    void setItemView(Item *) override
    {
        m_unfolded = m_wet || (m_ctx->hasFact && m_ctx->hasFact("event.paper.unfolded"));
        ensureImages();
        update();
    }

    QString caption() const override
    {
        if (m_wet)
            return QStringLiteral("沾水后的纸团显露出了新的红色图案。");
        return m_unfolded ? QStringLiteral("展开了纸团。")
                          : QStringLiteral("一个纸团。");
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        ensureImages();
        const QImage &image = m_unfolded ? m_unfoldedWithClue : m_fold;
        if (image.isNull())
            return;

        const QRectF target = itemImageDrawRect(image, size());
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(target, image);
    }

    void mousePressEvent(QMouseEvent *evt) override
    {
        if (evt->button() == Qt::LeftButton && !m_unfolded) {
            m_unfolded = true;
            if (m_ctx->publishEvent)
                m_ctx->publishEvent("paper.unfolded");
            update();
            emit captionChanged(caption());
        }
        evt->accept();
    }

private:
    bool m_wet = false;
    bool m_loaded = false;
    bool m_unfolded = false;
    ItemViewContext *m_ctx = nullptr;
    QString m_renderedCode;
    QImage m_fold;
    QImage m_unfoldedBase;
    QImage m_unfoldedWithClue;

    void ensureImages()
    {
        if (!m_loaded) {
            m_loaded = true;
            m_fold = ItemIcons::imageIcon(QStringLiteral("paper_fold.png"));
            QImage unfolded = ItemIcons::imageIcon(QStringLiteral("paper_unfold.png"));
            if (!unfolded.isNull())
                m_unfoldedBase = unfolded.convertToFormat(QImage::Format_ARGB32);
        }
        if (m_unfoldedBase.isNull())
            return;

        if (!m_wet) {
            if (!m_unfoldedWithClue.isNull())
                return;
            m_unfoldedWithClue = m_unfoldedBase.copy();
            QPainter painter(&m_unfoldedWithClue);
            painter.setRenderHint(QPainter::Antialiasing, true);
            painter.setRenderHint(QPainter::TextAntialiasing, true);

            QFont font(QStringLiteral("Segoe Print"));
            font.setPixelSize(34);
            font.setBold(true);
            painter.setFont(font);
            painter.setPen(QColor(193, 32, 32));
            painter.drawText(QRectF(35, 80, 484, 75), Qt::AlignCenter,
                             QStringLiteral("a=1      b=2      ..."));
            painter.drawText(QRectF(25, 215, 504, 75), Qt::AlignCenter,
                             QStringLiteral("18    05    20    01    23"));
            return;
        }

        const DynamicCodeRegistry *codes = m_ctx != nullptr ? m_ctx->dynamicCodes : nullptr;
        const QString code = (codes != nullptr)
            ? codes->code(QStringLiteral("study_zn"), QStringLiteral("7,6,16,6"))
            : QStringLiteral("7,6,16,6");
        if (!m_unfoldedWithClue.isNull() && m_renderedCode == code)
            return;
        m_renderedCode = code;

        QString a = QStringLiteral("7"), b = QStringLiteral("6");
        QString c = QStringLiteral("16"), d = QStringLiteral("6");
        const QStringList parts = code.split(QLatin1Char(','), Qt::SkipEmptyParts);
        if (parts.size() == 4) {
            a = parts[0];
            b = parts[1];
            c = parts[2];
            d = parts[3];
        }

        m_unfoldedWithClue = m_unfoldedBase.copy();
        const qreal W = m_unfoldedWithClue.width();
        const qreal H = m_unfoldedWithClue.height();
        QPainter painter(&m_unfoldedWithClue);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);

        const QColor ink(156, 12, 12);

        // 右上角提示：D -> [D]
        {
            const qreal stroke = qMax<qreal>(2.4, W * 0.0055);
            painter.setPen(QPen(ink, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(Qt::NoBrush);
            const qreal y0 = H * 0.065;
            const qreal h = H * 0.125;
            const qreal dW = W * 0.042;
            const qreal xLeft = W * 0.735;

            // 左侧半圆 D
            painter.drawLine(QPointF(xLeft, y0), QPointF(xLeft, y0 + h));
            painter.drawArc(QRectF(xLeft - dW, y0, dW * 2.0, h), -90 * 16, 180 * 16);

            // 中间箭头 ->
            const qreal ay = y0 + h * 0.5;
            const qreal ax1 = W * 0.808;
            const qreal ax2 = W * 0.848;
            painter.drawLine(QPointF(ax1, ay), QPointF(ax2, ay));
            painter.drawLine(QPointF(ax2 - W * 0.012, ay - H * 0.016), QPointF(ax2, ay));
            painter.drawLine(QPointF(ax2 - W * 0.012, ay + H * 0.016), QPointF(ax2, ay));

            // 右侧方框内嵌 D
            const qreal xRight = W * 0.885;
            painter.drawRect(QRectF(xRight, y0, dW, h));
            painter.drawArc(QRectF(xRight - dW, y0, dW * 2.0, h), -90 * 16, 180 * 16);
        }

        // 中左：大红色 Z（上方 a，下方 b）
        const qreal letterStroke = qMax<qreal>(4.5, W * 0.0105);
        painter.setPen(QPen(ink, letterStroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        {
            const qreal zx1 = W * 0.275;
            const qreal zx2 = W * 0.378;
            const qreal zy1 = H * 0.370;
            const qreal zy2 = H * 0.655;
            painter.drawLine(QPointF(zx1, zy1), QPointF(zx2, zy1));
            painter.drawLine(QPointF(zx2, zy1), QPointF(zx1, zy2));
            painter.drawLine(QPointF(zx1, zy2), QPointF(zx2, zy2));
        }

        // 中右：大红色 N（左侧 c，右侧 d）
        {
            const qreal nx1 = W * 0.535;
            const qreal nx2 = W * 0.635;
            const qreal ny1 = H * 0.365;
            const qreal ny2 = H * 0.670;
            painter.drawLine(QPointF(nx1, ny2), QPointF(nx1, ny1));
            painter.drawLine(QPointF(nx1, ny1), QPointF(nx2, ny2));
            painter.drawLine(QPointF(nx2, ny2), QPointF(nx2, ny1));
        }

        // 四个数字 (a, b, c, d)
        QFont numFont(QStringLiteral("Microsoft YaHei UI"));
        numFont.setPixelSize(qMax(18, int(H * 0.068)));
        painter.setFont(numFont);
        painter.setPen(ink);

        painter.drawText(QRectF(W * 0.25, H * 0.27, W * 0.16, H * 0.09), Qt::AlignCenter, a);
        painter.drawText(QRectF(W * 0.25, H * 0.67, W * 0.16, H * 0.09), Qt::AlignCenter, b);
        painter.drawText(QRectF(W * 0.42, H * 0.47, W * 0.10, H * 0.10), Qt::AlignCenter, c);
        painter.drawText(QRectF(W * 0.65, H * 0.47, W * 0.10, H * 0.10), Qt::AlignCenter, d);
    }
};

} // namespace

ItemViewContent *BloodPaperItem::createView(ItemViewContext &, QWidget *parent)
{
    return new BloodPaperContent(parent);
}

PaperItem::PaperItem(QString id, QString name, QString description, QImage icon,
                     bool wet)
    : Item(std::move(id), std::move(name), std::move(description),
           std::move(icon))
    , m_wet(wet)
{
}

ItemViewContent *PaperItem::createView(ItemViewContext &context, QWidget *parent)
{
    return new PaperItemContent(m_wet, &context, parent);
}
