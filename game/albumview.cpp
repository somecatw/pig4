#include "albumview.h"

#include <QFrame>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

namespace {

constexpr int kPerPage = 6;
constexpr int kTotalMax = 24;
constexpr int kTileW = 210;
constexpr int kTileH = 140;
constexpr int kCardW = 468;
constexpr int kCardH = 548;
constexpr int kGridW = 432;
constexpr int kGridH = 440;

// 缩略图卡片：整块可点开，右上角 × 直接删除（原版就是立即删），
// 左上角显示拍照时的房间名。
class PhotoTile : public QWidget
{
public:
    PhotoTile(int index, const QPixmap &pixmap, const QString &label,
              QWidget *parent = nullptr)
        : QWidget(parent)
        , m_index(index)
        , m_pixmap(pixmap)
        , m_label(label)
    {
        setFixedSize(kTileW, kTileH);
        setCursor(Qt::PointingHandCursor);
    }

    std::function<void(int)> onOpen;
    std::function<void(int)> onDelete;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(QColor(0x2e, 0x2e, 0x36), 1.0));
        p.setBrush(QColor(0x17, 0x17, 0x1d));
        p.drawRoundedRect(card, 5, 5);

        const QRectF thumbRect(5, 5, kTileW - 10, kTileH - 10);
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(thumbRect, 3, 3);
        p.setClipPath(clip);
        if (m_pixmap.isNull()) {
            p.fillRect(thumbRect, QColor(0x0e, 0x0e, 0x12));
            p.setPen(QColor(0x6a, 0x6a, 0x74));
            QFont f;
            f.setPixelSize(12);
            p.setFont(f);
            p.drawText(thumbRect, Qt::AlignCenter, QStringLiteral("照片丢失"));
        } else {
            const QPixmap scaled = m_pixmap.scaled(
                thumbRect.size().toSize(), Qt::KeepAspectRatioByExpanding,
                Qt::SmoothTransformation);
            const QRect src((scaled.width() - int(thumbRect.width())) / 2,
                            (scaled.height() - int(thumbRect.height())) / 2,
                            int(thumbRect.width()), int(thumbRect.height()));
            p.drawPixmap(thumbRect, scaled, src);
        }
        p.restore();

        if (!m_label.isEmpty()) {
            QFont labelFont;
            labelFont.setPixelSize(11);
            p.setFont(labelFont);
            const QFontMetrics metrics(labelFont);
            const QRectF textRect = metrics.boundingRect(m_label);
            const QRectF chip(thumbRect.left() + 6, thumbRect.top() + 6,
                              textRect.width() + 12, 18);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 165));
            p.drawRoundedRect(chip, 3, 3);
            p.setPen(QColor(0xf0, 0xf0, 0xf3));
            p.drawText(chip, Qt::AlignCenter, m_label);
        }

        const QRectF badge = deleteRect();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 175));
        p.drawRoundedRect(badge, 5, 5);
        p.setPen(QPen(QColor(0xe8, 0xe8, 0xec), 2.0,
                      Qt::SolidLine, Qt::RoundCap));
        const QRectF cross = badge.adjusted(7, 7, -7, -7);
        p.drawLine(cross.topLeft(), cross.bottomRight());
        p.drawLine(cross.topRight(), cross.bottomLeft());
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            if (deleteRect().contains(event->position())) {
                if (onDelete)
                    onDelete(m_index);
            } else if (onOpen) {
                onOpen(m_index);
            }
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

private:
    QRectF deleteRect() const
    {
        return QRectF(kTileW - 28, 4, 24, 24);
    }

    int m_index = 0;
    QPixmap m_pixmap;
    QString m_label;
};

// 面板内的大图查看：铺满 2×3 区域，点击返回。
class BigPhotoView : public QWidget
{
public:
    BigPhotoView(const QPixmap &pixmap, const QString &caption,
                 QWidget *parent = nullptr)
        : QWidget(parent)
        , m_pixmap(pixmap)
    {
        setObjectName(QStringLiteral("albumBig"));
        setAttribute(Qt::WA_StyledBackground, true);
        setStyleSheet(QStringLiteral(
            "QWidget#albumBig { background-color: #050507;"
            " border: 1px solid #2c2c34; border-radius: 6px; }"));

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        m_image = new QLabel(this);
        m_image->setAlignment(Qt::AlignCenter);
        m_image->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_image->setText(QStringLiteral("照片丢失"));
        m_image->setStyleSheet(
            "color: #6a6a74; font-size: 13px; background: transparent;");
        layout->addWidget(m_image, 1);

        auto *hint = new QLabel(caption, this);
        hint->setAlignment(Qt::AlignCenter);
        hint->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        hint->setStyleSheet(
            "color: #9a9aa4; font-size: 13px; background: transparent;"
            "padding: 8px;");
        layout->addWidget(hint, 0);

        rescale();
    }

    std::function<void()> onClose;

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        rescale();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && onClose)
            onClose();
        event->accept();
    }

private:
    void rescale()
    {
        if (m_pixmap.isNull())
            return;
        const QSize target(qMax(1, width() - 24), qMax(1, height() - 44));
        m_image->setPixmap(m_pixmap.scaled(target, Qt::KeepAspectRatio,
                                           Qt::SmoothTransformation));
    }

    QPixmap m_pixmap;
    QLabel *m_image = nullptr;
};

} // namespace

AlbumView::AlbumView(QList<PhotoEntry> *photos, QWidget *parent)
    : OverlayContent(parent)
    , m_photos(photos)
{
    setObjectName(QStringLiteral("albumView"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
        "QWidget#albumView { background: transparent; }"
        "QFrame#albumCard {"
        "  background-color: rgba(6, 6, 8, 235);"
        "  border: 1.5px solid #e6e6e6;"
        "}"
        "QLabel#albumTitle { color: #f1f1f3; font-size: 20px; font-weight: 600;"
        "  background: transparent; }"
        "QLabel#albumCount { color: #8a8a94; font-size: 12px;"
        "  background: transparent; }"
        "QLabel#albumPageLabel { color: #b8b8c2; font-size: 12px;"
        "  background: transparent; }"
        "QLabel#albumHint { color: #8a8a94; font-size: 13px;"
        "  background: transparent; }"
        "QToolButton#albumClose {"
        "  background: transparent; color: #f0f0f0;"
        "  border: 1.5px solid #e6e6e6; font-size: 16px; font-weight: 600; }"
        "QToolButton#albumClose:hover { background-color: rgba(255, 255, 255, 35); }"
        "QPushButton#albumPage {"
        "  background: transparent; color: #dddddd; border: 1px solid #404040;"
        "  border-radius: 4px; font-size: 14px; padding: 1px 10px; }"
        "QPushButton#albumPage:hover { background: #303030; }"
        "QPushButton#albumPage:disabled { color: #555555; border-color: #2a2a2a; }"));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addStretch(1);
    auto *row = new QHBoxLayout();
    row->addStretch(1);

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("albumCard"));
    m_card->setFixedSize(kCardW, kCardH);

    auto *cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(18, 12, 12, 14);
    cardLayout->setSpacing(8);

    auto *header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(10);
    auto *title = new QLabel(QStringLiteral("相册"), m_card);
    title->setObjectName(QStringLiteral("albumTitle"));
    header->addWidget(title, 0, Qt::AlignVCenter);
    m_count = new QLabel(m_card);
    m_count->setObjectName(QStringLiteral("albumCount"));
    header->addWidget(m_count, 0, Qt::AlignVCenter);
    header->addStretch(1);

    auto *closeButton = new QToolButton(m_card);
    closeButton->setObjectName(QStringLiteral("albumClose"));
    closeButton->setText(QStringLiteral("✕"));
    closeButton->setFixedSize(28, 28);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    connect(closeButton, &QToolButton::clicked,
            this, &OverlayContent::closeRequested);
    header->addWidget(closeButton, 0, Qt::AlignVCenter);
    cardLayout->addLayout(header);

    m_stackArea = new QWidget(m_card);
    m_stackArea->setFixedSize(kGridW, kGridH);
    auto *stackLayout = new QVBoxLayout(m_stackArea);
    stackLayout->setContentsMargins(0, 0, 0, 0);
    stackLayout->setSpacing(0);

    m_gridHost = new QWidget(m_stackArea);
    auto *gridWrap = new QVBoxLayout(m_gridHost);
    gridWrap->setContentsMargins(0, 0, 0, 0);
    gridWrap->addStretch(1);
    auto *gridRow = new QHBoxLayout();
    gridRow->addStretch(1);
    m_grid = new QGridLayout();
    m_grid->setHorizontalSpacing(12);
    m_grid->setVerticalSpacing(10);
    gridRow->addLayout(m_grid, 0);
    gridRow->addStretch(1);
    gridWrap->addLayout(gridRow);
    gridWrap->addStretch(1);
    stackLayout->addWidget(m_gridHost, 1);

    m_emptyHint = new QLabel(
        QStringLiteral("还没有照片。用顶部的相机按钮拍一张吧。"), m_stackArea);
    m_emptyHint->setObjectName(QStringLiteral("albumHint"));
    m_emptyHint->setAlignment(Qt::AlignCenter);
    m_emptyHint->setWordWrap(true);
    m_emptyHint->hide();
    stackLayout->addWidget(m_emptyHint, 1);

    cardLayout->addWidget(m_stackArea, 0, Qt::AlignHCenter);

    m_footer = new QWidget(m_card);
    auto *footerRow = new QHBoxLayout(m_footer);
    footerRow->setContentsMargins(0, 0, 0, 0);
    footerRow->setSpacing(12);
    footerRow->addStretch(1);
    m_prev = new QPushButton(QStringLiteral("‹"), m_footer);
    m_prev->setObjectName(QStringLiteral("albumPage"));
    m_prev->setFixedSize(32, 26);
    m_prev->setFocusPolicy(Qt::NoFocus);
    m_prev->setCursor(Qt::PointingHandCursor);
    connect(m_prev, &QPushButton::clicked, this, [this] {
        if (m_page > 0) {
            --m_page;
            rebuildPage();
        }
    });
    footerRow->addWidget(m_prev, 0, Qt::AlignVCenter);
    m_pageLabel = new QLabel(m_footer);
    m_pageLabel->setObjectName(QStringLiteral("albumPageLabel"));
    m_pageLabel->setAlignment(Qt::AlignCenter);
    footerRow->addWidget(m_pageLabel, 0, Qt::AlignVCenter);
    m_next = new QPushButton(QStringLiteral("›"), m_footer);
    m_next->setObjectName(QStringLiteral("albumPage"));
    m_next->setFixedSize(32, 26);
    m_next->setFocusPolicy(Qt::NoFocus);
    m_next->setCursor(Qt::PointingHandCursor);
    connect(m_next, &QPushButton::clicked, this, [this] {
        if (m_page + 1 < pageCount()) {
            ++m_page;
            rebuildPage();
        }
    });
    footerRow->addWidget(m_next, 0, Qt::AlignVCenter);
    footerRow->addStretch(1);
    cardLayout->addWidget(m_footer, 0);

    row->addWidget(m_card, 0);
    row->addStretch(1);
    outer->addLayout(row);
    outer->addStretch(1);

    rebuildPage();
}

bool AlbumView::handleContentKey(QKeyEvent *evt)
{
    if (m_bigView != nullptr && evt->key() == Qt::Key_Escape) {
        closeBig();
        return true;
    }
    return OverlayContent::handleContentKey(evt);
}

int AlbumView::pageCount() const
{
    const int total = m_photos != nullptr ? m_photos->size() : 0;
    return (total + kPerPage - 1) / kPerPage;
}

void AlbumView::rebuildPage()
{
    while (QLayoutItem *item = m_grid->takeAt(0)) {
        if (QWidget *widget = item->widget())
            widget->deleteLater();
        delete item;
    }

    const int total = m_photos != nullptr ? m_photos->size() : 0;
    const int pages = pageCount();
    m_page = qBound(0, m_page, qMax(0, pages - 1));
    m_count->setText(QStringLiteral("%1/%2").arg(total).arg(kTotalMax));

    if (total == 0) {
        m_gridHost->hide();
        m_footer->hide();
        m_emptyHint->show();
        return;
    }

    m_emptyHint->hide();
    m_gridHost->show();
    m_footer->show();

    const int start = m_page * kPerPage;
    const int end = qMin(start + kPerPage, total);
    for (int i = start; i < end; ++i) {
        QWidget *tile = createTile(i);
        m_grid->addWidget(tile, (i - start) / 2, (i - start) % 2,
                          Qt::AlignCenter);
    }
    updatePager();
}

void AlbumView::updatePager()
{
    const int pages = pageCount();
    m_pageLabel->setText(QStringLiteral("%1/%2")
                             .arg(m_page + 1)
                             .arg(qMax(1, pages)));
    m_prev->setEnabled(m_page > 0);
    m_next->setEnabled(m_page + 1 < pages);
}

QWidget *AlbumView::createTile(int index)
{
    if (m_photos == nullptr || index < 0 || index >= m_photos->size())
        return new QWidget(m_stackArea);
    const PhotoEntry &entry = m_photos->at(index);

    auto *tile = new PhotoTile(index, QPixmap(MediaPool::filePath(entry.media)),
                               entry.label);
    tile->onOpen = [this](int i) { showBig(i); };
    tile->onDelete = [this](int i) { removeAt(i); };
    return tile;
}

void AlbumView::showBig(int index)
{
    if (m_photos == nullptr || index < 0 || index >= m_photos->size())
        return;
    closeBig();

    const PhotoEntry &entry = m_photos->at(index);
    QString caption = entry.label;
    caption = caption.isEmpty()
        ? QStringLiteral("点击返回 · Esc")
        : caption + QStringLiteral("  ·  点击返回 · Esc");
    auto *big = new BigPhotoView(QPixmap(MediaPool::filePath(entry.media)),
                                 caption, this);
    // 比相册卡大：对齐原版，约占 3D 视图的 80%。
    const QRect area = rect();
    const QSize bigSize(qMax(1, area.width() * 4 / 5),
                        qMax(1, area.height() * 4 / 5));
    big->setGeometry(QRect(QPoint(area.center().x() - bigSize.width() / 2,
                                  area.center().y() - bigSize.height() / 2),
                           bigSize));
    big->onClose = [this] { closeBig(); };
    m_card->hide();
    m_bigView = big;
    big->show();
    big->raise();
}

void AlbumView::closeBig()
{
    if (m_bigView == nullptr)
        return;
    QWidget *view = m_bigView;
    m_bigView = nullptr;
    view->hide();
    view->deleteLater();
    m_card->show();
}

void AlbumView::removeAt(int index)
{
    if (m_photos == nullptr || index < 0 || index >= m_photos->size())
        return;
    const QString media = m_photos->at(index).media;
    m_photos->removeAt(index);
    if (!media.isEmpty())
        emit photoRemoved(media);
    if (m_page >= pageCount())
        m_page = qMax(0, pageCount() - 1);
    rebuildPage();
}
