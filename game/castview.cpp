#include "castview.h"

#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QPushButton>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

CastView::CastView(const QString &cgDirectory,
                   const QString &castFilePath,
                   QWidget *parent)
    : QWidget(parent)
    , m_castFilePath(castFilePath)
{
    setObjectName(QStringLiteral("castView"));
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setFocusPolicy(Qt::StrongFocus);

    if (!cgDirectory.isEmpty())
        m_logo.load(QDir(cgDirectory).filePath(QStringLiteral("logo.png")));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(64, 24, 48, 36);
    root->addStretch(1);

    auto *bottomRow = new QHBoxLayout();
    m_skipButton = new QPushButton(QStringLiteral("Skip"), this);
    m_skipButton->setCursor(Qt::PointingHandCursor);
    m_skipButton->setFocusPolicy(Qt::NoFocus);
    m_skipButton->setStyleSheet(
        "QPushButton {"
        "  background: transparent; color: #dcdce0; border: none;"
        "  font-size: 20px; padding: 6px 12px;"
        "}"
        "QPushButton:hover { color: #ffffff; }");
    connect(m_skipButton, &QPushButton::clicked, this, [this] {
        stop();
        emit finished();
    });
    bottomRow->addWidget(m_skipButton, 0, Qt::AlignLeft | Qt::AlignBottom);
    bottomRow->addStretch(1);
    root->addLayout(bottomRow);

    m_timer = new QTimer(this);
    m_timer->setInterval(30);
    connect(m_timer, &QTimer::timeout, this, [this] {
        m_spinAngle = std::fmod(m_spinAngle + 0.54, 360.0);
        m_scrollY -= 1.2;

        const qreal lineHeight = 36.0;
        const qreal totalHeight = m_lines.size() * lineHeight;
        if (!m_lines.isEmpty() && m_scrollY + totalHeight < -40.0) {
            stop();
            emit finished();
            return;
        }
        update();
    });
}

void CastView::reloadCastText()
{
    m_lines.clear();
    if (m_castFilePath.isEmpty())
        return;
    QFile file(m_castFilePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    QTextStream in(&file);
    while (!in.atEnd())
        m_lines.append(in.readLine());
}

void CastView::start()
{
    reloadCastText();
    m_spinAngle = 25.0;
    m_scrollY = height() > 0 ? height() + 20.0 : 620.0;
    m_timer->start();
    setFocus();
    update();
}

void CastView::stop()
{
    if (m_timer != nullptr)
        m_timer->stop();
}

void CastView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), Qt::black);

    // 左侧：旋转深灰底衬 + Logo
    if (!m_logo.isNull()) {
        const qreal maxH = height() * 0.48;
        const qreal maxW = width() * 0.34;
        const qreal scale = std::min(maxW / std::max(1, m_logo.width()),
                                     maxH / std::max(1, m_logo.height()));
        const qreal w = m_logo.width() * scale;
        const qreal h = m_logo.height() * scale;
        const QRectF logoRect(width() * 0.25 - w * 0.5,
                              height() * 0.42 - h * 0.5,
                              w,
                              h);

        p.save();
        p.translate(logoRect.center());
        p.rotate(m_spinAngle);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(34, 34, 38));
        p.drawRect(QRectF(-w * 0.5, -h * 0.5, w, h));
        p.restore();

        p.drawPixmap(logoRect, m_logo,
                     QRectF(0, 0, m_logo.width(), m_logo.height()));
    }

    // 右侧：自下而上滚动的 Cast 文本（内容来自 assets/story/cast.txt）
    if (!m_lines.isEmpty()) {
        const QRectF rightArea(width() * 0.50, 0.0, width() * 0.46, height());
        p.save();
        p.setClipRect(rightArea);
        QFont font = p.font();
        font.setPixelSize(22);
        p.setFont(font);
        p.setPen(QColor(235, 235, 240));

        constexpr qreal lineHeight = 36.0;
        qreal y = m_scrollY;
        for (const QString &line : m_lines) {
            if (y + lineHeight >= 0.0 && y <= height()) {
                p.drawText(QRectF(rightArea.left(), y, rightArea.width(), lineHeight),
                           Qt::AlignCenter, line);
            }
            y += lineHeight;
        }
        p.restore();
    }
}

void CastView::keyPressEvent(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_Escape && !evt->isAutoRepeat()) {
        stop();
        emit finished();
        return;
    }
    QWidget::keyPressEvent(evt);
}
