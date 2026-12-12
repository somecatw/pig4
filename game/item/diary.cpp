#include "diary.h"
#include "itemicons.h"

#include <QAbstractTextDocumentLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextOption>

#include <utility>

namespace {

constexpr int kWidth = 604;
constexpr int kHeight = 614;

// 书体帧（diary_0/1/2，533x550，内容从 x=1 开始）和翻页帧（diary_p0..p6，
// 604x614，书页占 x0..604 / y182..614）画布不同。书体放大 604/532 后下移
// 90px，两边书脊正好对齐（两张静止页 p6/p0 合成验证过）。
constexpr qreal kBookScale = 604.0 / 532.0;
constexpr qreal kBookOffsetX = -kBookScale;
constexpr qreal kBookOffsetY = 90.0;

constexpr int kPageTop = 182;
constexpr int kPageBottom = 614;

// diary_0 是 533x550 的共用画框，有效像素（合上的封面）只占右半幅
// x249..529 / y80..461；整幅绘制会明显偏右，合上时按内容裁剪并水平居中。
const QRectF kCoverSource(249, 80, 280, 381);

// 文字区按参考图留边：外侧 18px、靠书脊一侧约 30px；固定 30px 行距。
const QRectF kLeftTextRect(18, 205, 250, 389);
const QRectF kRightTextRect(340, 205, 245, 389);
const QColor kInk(0x3c, 0x3c, 0x3c);

QRectF bookTargetRect(const QImage &image)
{
    return QRectF(kBookOffsetX, kBookOffsetY,
                  image.width() * kBookScale, image.height() * kBookScale);
}

void applyPageStyle(QTextDocument *doc, const QRectF &rect)
{
    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(20);
    doc->setDefaultFont(font);
    doc->setDocumentMargin(0);
    doc->setTextWidth(rect.width());
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    doc->setDefaultTextOption(option);
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        QTextCursor cursor(block);
        QTextBlockFormat format = block.blockFormat();
        // 用固定行高，避免换字体后行距随字体度量漂移。
        format.setLineHeight(30, QTextBlockFormat::FixedHeight);
        cursor.setBlockFormat(format);
    }
}

} // namespace

DiaryItem::DiaryItem(QString id, QString name, QString description,
                     QImage icon, QStringList pages)
    : Item(std::move(id), std::move(name), std::move(description),
           std::move(icon))
    , m_pages(std::move(pages))
{
}

ItemViewContent *DiaryItem::createView(ItemViewContext &context, QWidget *parent)
{
    return new DiaryItemContent(m_pages, &context, parent);
}

DiaryItemContent::DiaryItemContent(const QStringList &pages,
                                   ItemViewContext *context, QWidget *parent)
    : ItemViewContent(parent)
    , m_pages(pages)
    , m_ctx(context)
{
    setMinimumSize(320, 300);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setCursor(Qt::PointingHandCursor);
    m_leftDoc = new QTextDocument(this);
    m_rightDoc = new QTextDocument(this);
    m_anim.setInterval(40);
    connect(&m_anim, &QTimer::timeout, this, [this] { tick(); });
}

QSize DiaryItemContent::sizeHint() const
{
    return QSize(kWidth, kHeight);
}

QTransform DiaryItemContent::contentTransform() const
{
    const qreal scale = qMin(width() / qreal(kWidth), height() / qreal(kHeight));
    const qreal ox = (width() - kWidth * scale) * 0.5;
    // 画布上方 kPageTop 是为翻页纸预留的空带，整幅居中会让书页看起来偏低；
    // 把页面带本身对到视图中心，顶部空带改为向上溢出（只裁到翻页瞬间的纸尖）。
    const qreal oy = (height() - kHeight * scale) * 0.5 - 0.5 * kPageTop * scale;
    return QTransform(scale, 0.0, 0.0, scale, ox, oy);
}

void DiaryItemContent::setItemView(Item *)
{
    ensureImages();
    m_anim.stop();
    m_phase = Phase::Closed;
    m_spread = 0;
    m_pendingSpread = 0;
    m_frame = 0;
    m_tick = 0;
    updateTexts(QString(), QString());
}

QString DiaryItemContent::caption() const
{
    return QStringLiteral("一本日记。");
}

void DiaryItemContent::ensureImages()
{
    if (!m_cover.isNull())
        return;
    m_cover = ItemIcons::diaryCoverIcon();
    m_openMid = ItemIcons::diaryOpeningIcon();
    m_open = ItemIcons::imageIcon(QStringLiteral("diary_2.png"));
    for (int i = 0; i < 7; ++i)
        m_pageFrames[i] = ItemIcons::imageIcon(QStringLiteral("diary_p%1.png").arg(i));
}

void DiaryItemContent::paintEvent(QPaintEvent *)
{
    ensureImages();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setTransform(contentTransform());

    auto drawBook = [&](const QImage &image) {
        if (!image.isNull())
            painter.drawImage(bookTargetRect(image), image);
    };

    if (m_phase == Phase::Closed) {
        if (!m_cover.isNull()) {
            const qreal w = kCoverSource.width() * kBookScale;
            const qreal h = kCoverSource.height() * kBookScale;
            const qreal y = kBookOffsetY + kCoverSource.top() * kBookScale;
            painter.drawImage(QRectF((kWidth - w) * 0.5, y, w, h),
                              m_cover, kCoverSource);
        }
        return;
    }
    if (m_phase == Phase::Opening) {
        if (m_tick < 3) {
            // diary_1 是整幅透视帧（内容撑满 533x550），按书体偏移会裁掉底边，
            // 直接铺满画布；它的书脊/纸边位置和静止帧基本重合。
            if (!m_openMid.isNull())
                painter.drawImage(QRectF(0.0, 0.0, kWidth, kHeight), m_openMid);
        } else {
            // 书已经摊开：白页跟着出现，避免翻开瞬间纸面突然弹出来。
            drawBook(m_open);
            painter.drawImage(QPointF(0.0, 0.0), m_pageFrames[6]);
            painter.drawImage(QPointF(0.0, 0.0), m_pageFrames[0]);
        }
        return;
    }

    drawBook(m_open);
    // 两层关系：白纸常驻在最底下，文字写在纸上，翻页帧最后盖住文字。
    painter.drawImage(QPointF(0.0, 0.0), m_pageFrames[6]);
    painter.drawImage(QPointF(0.0, 0.0), m_pageFrames[0]);
    paintPageText(painter);
    if (m_phase == Phase::Flipping) {
        const int frame = m_forward ? m_frame : 6 - m_frame;
        painter.drawImage(QPointF(0.0, 0.0), m_pageFrames[qBound(0, frame, 6)]);
    }
}

void DiaryItemContent::paintPageText(QPainter &painter) const
{
    auto drawDoc = [&](QTextDocument *doc, const QRectF &rect) {
        if (doc == nullptr || doc->isEmpty())
            return;
        painter.save();
        painter.translate(rect.topLeft());
        QAbstractTextDocumentLayout::PaintContext ctx;
        ctx.palette.setColor(QPalette::Text, kInk);
        doc->documentLayout()->draw(&painter, ctx);
        painter.restore();
    };
    drawDoc(m_leftDoc, kLeftTextRect);
    drawDoc(m_rightDoc, kRightTextRect);
}

void DiaryItemContent::updateTexts(const QString &left, const QString &right)
{
    m_leftDoc->setPlainText(left);
    applyPageStyle(m_leftDoc, kLeftTextRect);
    m_rightDoc->setPlainText(right);
    applyPageStyle(m_rightDoc, kRightTextRect);
    update();
}

void DiaryItemContent::publishPageEvent() const
{
    if (m_ctx == nullptr || !m_ctx->publishEvent)
        return;
    // 原版 page 2 / page 10 分别是第一个和第五个跨页（note 下标）。
    if (m_spread == 0)
        m_ctx->publishEvent(QStringLiteral("diary.page.2"));
    else if (m_spread == 8)
        m_ctx->publishEvent(QStringLiteral("diary.page.10"));
}

void DiaryItemContent::mousePressEvent(QMouseEvent *evt)
{
    if (evt->button() != Qt::LeftButton)
        return;
    const QPointF pos = contentTransform().inverted().map(evt->position());

    if (m_phase == Phase::Closed) {
        m_phase = Phase::Opening;
        m_tick = 0;
        m_spread = 0;
        m_anim.start();
        update();
        return;
    }
    if (m_phase != Phase::Spread)
        return;

    // 原版是整页命中（down/up 两张整页贴片）：点右页往后翻、点左页往前翻；
    // 第一个跨页再往前就合上封面。
    const QRectF leftPage(0, kPageTop, 302, kPageBottom - kPageTop);
    const QRectF rightPage(302, kPageTop, kWidth - 302, kPageBottom - kPageTop);
    if (rightPage.contains(pos)) {
        startFlip(true);
    } else if (leftPage.contains(pos)) {
        if (m_spread == 0)
            closeBook();
        else
            startFlip(false);
    }
}

void DiaryItemContent::startFlip(bool forward)
{
    const int maxStart = m_pages.isEmpty() ? 0 : ((m_pages.size() - 1) & ~1);
    if (forward) {
        if (m_spread + 2 > maxStart)
            return;
        m_pendingSpread = m_spread + 2;
        // 原版在动画开始前就更新右页文字，翻起的白页只是盖住它。
        updateTexts(m_pages.value(m_spread), m_pages.value(m_pendingSpread + 1));
    } else {
        m_pendingSpread = m_spread - 2;
        // 往前翻时先更新左页，翻页动画会把它露出来。
        updateTexts(m_pages.value(m_pendingSpread), m_pages.value(m_spread + 1));
    }
    m_forward = forward;
    m_frame = 0;
    m_phase = Phase::Flipping;
    m_anim.start();
    update();
}

void DiaryItemContent::finishFlip()
{
    m_spread = m_pendingSpread;
    m_phase = Phase::Spread;
    updateTexts(m_pages.value(m_spread), m_pages.value(m_spread + 1));
    publishPageEvent();
}

void DiaryItemContent::closeBook()
{
    m_anim.stop();
    m_phase = Phase::Closed;
    m_spread = 0;
    m_pendingSpread = 0;
    m_frame = 0;
    updateTexts(QString(), QString());
}

void DiaryItemContent::tick()
{
    if (m_phase == Phase::Opening) {
        ++m_tick;
        if (m_tick >= 5) {
            m_anim.stop();
            m_phase = Phase::Spread;
            m_spread = 0;
            updateTexts(m_pages.value(0), m_pages.value(1));
            if (m_ctx != nullptr && m_ctx->publishEvent)
                m_ctx->publishEvent(QStringLiteral("diary.opened"));
            publishPageEvent();
        }
        update();
        return;
    }
    if (m_phase == Phase::Flipping) {
        ++m_frame;
        if (m_frame > 6) {
            m_anim.stop();
            finishFlip();
        }
        update();
    }
}
