#include "castview.h"

#include <QDir>
#include <QFile>
#include <QFont>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QPushButton>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace {
constexpr qreal columnWidth = 0.46;
}

CastView::CastView(const QString &cgDirectory,
                   const QString &castFilePath,
                   QWidget *parent)
    : QWidget(parent)
    , m_castFilePath(castFilePath)
{
    setObjectName(QStringLiteral("castView"));
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setFocusPolicy(Qt::StrongFocus);

    m_credits.setUndoRedoEnabled(false);
    m_credits.setDocumentMargin(0);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_credits.setDefaultTextOption(option);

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

        if (m_credits.isEmpty() || m_scrollY + m_credits.size().height() < -40.0) {
            stop();
            emit finished();
            return;
        }
        update();
    });
}

void CastView::reloadCastText()
{
    m_credits.clear();
    m_credits.setTextWidth(width() * columnWidth);
    if (m_castFilePath.isEmpty())
        return;
    QFile file(m_castFilePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    QTextStream in(&file);
    QTextCursor cursor(&m_credits);
    bool first = true;
    while (!in.atEnd()) {
        const QString raw = in.readLine();
        const QString line = raw.trimmed();
        // 缩进表示署名下的小字。只有空白的行仍保留原来的段间距。
        const bool note = !line.isEmpty() && raw.front().isSpace();
        QFont face = font();
        face.setPixelSize(note ? 16 : 22);
        QTextCharFormat style;
        style.setFont(face);
        style.setForeground(note ? QColor(169, 173, 184) : QColor(235, 235, 240));

        QTextBlockFormat block;
        block.setAlignment(Qt::AlignCenter);
        block.setLineHeight(note ? 24 : 36, QTextBlockFormat::FixedHeight);
        if (first) {
            cursor.setBlockFormat(block);
            first = false;
        } else {
            cursor.insertBlock(block, style);
        }
        cursor.insertText(line, style);
    }
}

void CastView::resizeEvent(QResizeEvent *evt)
{
    QWidget::resizeEvent(evt);
    m_credits.setTextWidth(width() * columnWidth);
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
    p.translate(width() * 0.50, m_scrollY);
    m_credits.drawContents(&p, QRectF(0, -m_scrollY, m_credits.textWidth(), height()));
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
