#include "titleview.h"
#include "endingview.h"
#include "savetimeline.h"

#include <QDir>
#include <QFile>
#include <QTextEdit>
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
#include <QScroller>
#endif
#include <QTextBlockFormat>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

TitleView::TitleView(const QString &cgDirectory, QWidget *parent)
    : QWidget(parent), m_cgDirectory(cgDirectory)
{
    setObjectName(QStringLiteral("titleView"));
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setFocusPolicy(Qt::StrongFocus);

    if (!cgDirectory.isEmpty()) {
        const QDir dir(cgDirectory);
        m_background.load(dir.filePath(QStringLiteral("主界面.jpg")));
        m_logo.load(dir.filePath(QStringLiteral("logo.png")));
    }

    setStyleSheet(
        "QPushButton[titleBtn=\"true\"] {"
        "  background: transparent;"
        "  color: #f2f2f2;"
        "  border: none;"
        "  font-size: 24px;"
        "  font-weight: 600;"
        "  padding: 8px 14px;"
        "}"
        "QPushButton[titleBtn=\"true\"]:hover { color: #ff7050; }"
        "QPushButton[titleBtn=\"true\"]:disabled { color: rgba(160, 160, 165, 130); }"
        "QLabel#titleNotice {"
        "  color: #ffd15c;"
        "  background-color: rgba(0, 0, 0, 180);"
        "  border: 1px solid rgba(255, 255, 255, 45);"
        "  border-radius: 4px;"
        "  padding: 6px 16px;"
        "  font-size: 14px;"
        "}");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(40, 24, 40, 48);
    root->setSpacing(12);

    root->addStretch(1);

    m_noticeLabel = new QLabel(this);
    m_noticeLabel->setObjectName(QStringLiteral("titleNotice"));
    m_noticeLabel->setAlignment(Qt::AlignCenter);
    m_noticeLabel->hide();
    root->addWidget(m_noticeLabel, 0, Qt::AlignHCenter);

    m_noticeTimer = new QTimer(this);
    m_noticeTimer->setSingleShot(true);
    connect(m_noticeTimer, &QTimer::timeout, m_noticeLabel, &QWidget::hide);

    auto *btnRow = new QHBoxLayout();
    btnRow->setContentsMargins(16, 0, 16, 0);
    btnRow->setSpacing(0);

    auto addMenuBtn = [&](const QString &text, bool enabled, auto handler) {
        auto *btn = new QPushButton(text, this);
        btn->setProperty("titleBtn", true);
        btn->setEnabled(enabled);
        btn->setFocusPolicy(Qt::NoFocus);
        if (enabled)
            btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QPushButton::clicked, this, handler);
        btnRow->addWidget(btn);
        return btn;
    };

    addMenuBtn(QStringLiteral("●新的游戏●"), true, [this] {
        emit newGameRequested();
    });
    btnRow->addStretch(1);
    addMenuBtn(QStringLiteral("●读取进度●"), true, [this] {
        openTimeline();
    });
    btnRow->addStretch(1);
    addMenuBtn(QStringLiteral("●成就一览●"), true, [this] {
        openEndings();
    });
    btnRow->addStretch(1);
    addMenuBtn(QStringLiteral("●后日谈●"), false, [] {});
    btnRow->addStretch(1);
    addMenuBtn(QStringLiteral("●关于改编●"), true, &TitleView::openAbout);

    root->addLayout(btnRow);

    // 背后黑色矩形约 20 秒转一圈（18°/s，30ms 步进 0.54°）。
    m_spinTimer = new QTimer(this);
    m_spinTimer->setInterval(30);
    connect(m_spinTimer, &QTimer::timeout, this, [this] {
        m_spinAngle = std::fmod(m_spinAngle + 0.54, 360.0);
        update();
    });
}

void TitleView::showNotice(const QString &text, int durationMs)
{
    if (m_noticeLabel == nullptr)
        return;
    m_noticeLabel->setText(text);
    m_noticeLabel->adjustSize();
    m_noticeLabel->show();
    if (m_noticeTimer != nullptr)
        m_noticeTimer->start(durationMs);
}

void TitleView::openEndings(const QString &selected)
{
    closeEndings();
    m_endings = new EndingView(m_cgDirectory, selected, this);
    connect(m_endings, &EndingView::backRequested, this, &TitleView::closeEndings);
    connect(m_endings, &EndingView::loadRequested, this, &TitleView::openTimeline);
    m_endings->setGeometry(rect());
    m_endings->show();
    m_endings->raise();
    m_endings->setFocus();
    m_spinTimer->stop();
}

void TitleView::closeEndings()
{
    if (!m_endings)
        return;
    m_endings->hide();
    m_endings->deleteLater();
    m_endings = nullptr;
    if (isVisible())
        m_spinTimer->start();
    setFocus();
}

void TitleView::openAbout()
{
    if (m_about)
        return;

    // 每次打开都重读，方便直接修改发行目录里的正文。
    QFile file(QDir::cleanPath(QDir(m_cgDirectory).filePath(QStringLiteral("../story/about.txt"))));
    if (m_cgDirectory.isEmpty() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        showNotice(QStringLiteral("无法读取改编说明。"));
        return;
    }

    m_about = new QWidget(this);
    m_about->setObjectName(QStringLiteral("aboutPage"));
    m_about->setStyleSheet(
        "QWidget#aboutPage { background: #080808; }"
        "QLabel { color: #38e038; font-size: 26px; font-weight: 600; }"
        "QTextEdit { background: #080808; color: #f2f2f2; border: 1px solid #ddd;"
        "  font-size: 18px; padding: 18px 24px; }");
    auto *layout = new QVBoxLayout(m_about);
    layout->setContentsMargins(64, 32, 64, 24);
    layout->setSpacing(20);
    layout->addWidget(new QLabel(QStringLiteral("关于改编"), m_about), 0, Qt::AlignHCenter);

    auto *text = new QTextEdit(m_about);
    text->setReadOnly(true);
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
    QScroller::grabGesture(text->viewport(), QScroller::TouchGesture);
#endif
    text->setPlainText(QString::fromUtf8(file.readAll()));
    QTextCursor cursor(text->document());
    cursor.select(QTextCursor::Document);
    QTextBlockFormat format;
    format.setLineHeight(150, QTextBlockFormat::ProportionalHeight);
    cursor.mergeBlockFormat(format);
    layout->addWidget(text, 1);

    auto *back = new QPushButton(QStringLiteral("●返回●"), m_about);
    back->setProperty("titleBtn", true);
    back->setCursor(Qt::PointingHandCursor);
    connect(back, &QPushButton::clicked, this, &TitleView::closeAbout);
    layout->addWidget(back, 0, Qt::AlignHCenter);

    m_spinTimer->stop();
    m_about->setGeometry(rect());
    m_about->show();
    m_about->raise();
    text->setFocus();
}

void TitleView::closeAbout()
{
    if (!m_about)
        return;
    m_about->hide();
    m_about->deleteLater();
    m_about = nullptr;
    if (isVisible())
        m_spinTimer->start();
    setFocus();
}

void TitleView::openTimeline()
{
    if (m_timeline != nullptr)
        return;
    if (m_endings)
        m_endings->setEnabled(false);
    m_timeline = new SaveTimelineView(QString(), false, QDateTime(), this);
    m_timeline->setGeometry(rect());
    connect(m_timeline, &OverlayContent::closeRequested,
            this, &TitleView::closeTimeline);
    connect(m_timeline, &SaveTimelineView::loadRequested, this,
            [this](const QString &slotId, int nodeId) {
        closeTimeline();
        closeEndings();
        emit timelineLoadRequested(slotId, nodeId);
    });
    connect(m_timeline, &SaveTimelineView::storageChanged, this,
            &TitleView::timelineStorageChanged);
    m_timeline->show();
    m_timeline->raise();
}

void TitleView::closeTimeline()
{
    if (m_timeline == nullptr)
        return;
    SaveTimelineView *view = m_timeline;
    m_timeline = nullptr;
    view->hide();
    view->deleteLater();
    if (m_endings) {
        m_endings->setEnabled(true);
        m_endings->setFocus();
    } else {
        setFocus();
    }
}

void TitleView::keyPressEvent(QKeyEvent *evt)
{
    if ((m_timeline || m_endings || m_about) && evt->key() == Qt::Key_Escape) {
        if (m_about)
            closeAbout();
        else if (m_timeline)
            closeTimeline();
        else
            closeEndings();
        evt->accept();
        return;
    }
    QWidget::keyPressEvent(evt);
}

void TitleView::resizeEvent(QResizeEvent *evt)
{
    QWidget::resizeEvent(evt);
    if (m_about)
        m_about->setGeometry(rect());
    if (m_endings)
        m_endings->setGeometry(rect());
    if (m_timeline != nullptr)
        m_timeline->setGeometry(rect());
}

void TitleView::showEvent(QShowEvent *evt)
{
    QWidget::showEvent(evt);
    if (m_about)
        return;
    if (m_endings)
        m_endings->setFocus();
    else if (m_spinTimer != nullptr && !m_spinTimer->isActive())
        m_spinTimer->start();
}

void TitleView::hideEvent(QHideEvent *evt)
{
    QWidget::hideEvent(evt);
    if (m_spinTimer != nullptr && m_spinTimer->isActive())
        m_spinTimer->stop();
}

void TitleView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), Qt::black);

    if (!m_background.isNull()) {
        p.drawPixmap(rect(), m_background,
                     QRectF(0, 0, m_background.width(), m_background.height()));
    }

    if (!m_logo.isNull()) {
        const qreal maxH = height() * 0.56;
        const qreal maxW = width() * 0.45;
        const qreal scale = std::min(maxW / std::max(1, m_logo.width()),
                                     maxH / std::max(1, m_logo.height()));
        const qreal w = m_logo.width() * scale;
        const qreal h = m_logo.height() * scale;
        const QRectF logoRect((width() - w) * 0.5,
                              height() * 0.16,
                              w,
                              h);

        // 背后旋转黑色矩形：与 logo 同尺寸，约 20s 转一圈。
        p.save();
        p.translate(logoRect.center());
        p.rotate(m_spinAngle);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 215));
        p.drawRect(QRectF(-w * 0.5, -h * 0.5, w, h));
        p.restore();

        p.drawPixmap(logoRect, m_logo,
                     QRectF(0, 0, m_logo.width(), m_logo.height()));

        // Logo 右下角红橙色 “3D 复刻版 / 3D remake”
        QFont cnFont = p.font();
        cnFont.setPixelSize(std::max(18, int(height() * 0.048)));
        cnFont.setBold(true);
        p.setFont(cnFont);
        p.setPen(QColor(0xe8, 0x45, 0x20));
        const qreal textX = logoRect.right() + 18.0;
        const qreal textY = logoRect.bottom() - h * 0.16;
        p.drawText(QPointF(textX, textY), QStringLiteral("3D 复刻版"));

        QFont enFont = p.font();
        enFont.setPixelSize(std::max(14, int(height() * 0.032)));
        enFont.setBold(false);
        p.setFont(enFont);
        p.drawText(QPointF(textX, textY + enFont.pixelSize() + 6),
                   QStringLiteral("3D remake"));
    }
}
