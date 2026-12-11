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
    const qreal oy = (height() - kHeight * scale) * 0.5;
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
    m_cover = ItemIcons::imageIcon(QStringLiteral("diary_0.png"));
    m_openMid = ItemIcons::imageIcon(QStringLiteral("diary_1.png"));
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
        drawBook(m_cover);
        return;
    }
    if (m_phase == Phase::Opening) {
        drawBook(m_tick < 3 ? m_openMid : m_open);
        return;
    }

    drawBook(m_open);
    // 两页白纸常驻；翻页帧只是盖在上面（静止帧 p6=左页、p0=右页）。
    painter.drawImage(QPointF(0.0, 0.0), m_pageFrames[6]);
    painter.drawImage(QPointF(0.0, 0.0), m_pageFrames[0]);
    if (m_phase == Phase::Flipping) {
        const int frame = m_forward ? m_frame : 6 - m_frame;
        painter.drawImage(QPointF(0.0, 0.0), m_pageFrames[qBound(0, frame, 6)]);
    }
    paintPageText(painter);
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

    // 右下角往后翻，左上角往前翻；翻回第一个跨页之前就合上封面。
    const QRectF nextZone(302, kPageBottom - 200, 302, 200);
    const QRectF prevZone(0, kPageTop, 302, 200);
    if (nextZone.contains(pos)) {
        startFlip(true);
    } else if (prevZone.contains(pos)) {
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
