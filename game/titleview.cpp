#include "titleview.h"
#include "savegame.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

TitleView::TitleView(const QString &cgDirectory,
                     RoomNameResolver roomNameResolver,
                     QWidget *parent)
    : QWidget(parent)
    , m_roomNameResolver(std::move(roomNameResolver))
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
        closeLoadDialog();
        emit newGameRequested();
    });
    btnRow->addStretch(1);
    addMenuBtn(QStringLiteral("●读取进度●"), true, [this] {
        openLoadDialog();
    });
    btnRow->addStretch(1);
    addMenuBtn(QStringLiteral("●成就一览●"), true, [this] {
        m_noticeLabel->setText(QStringLiteral("成就一览暂未实现。"));
        m_noticeLabel->show();
        QTimer::singleShot(1800, m_noticeLabel, &QWidget::hide);
    });
    btnRow->addStretch(1);
    addMenuBtn(QStringLiteral("●后日谈●"), false, [] {});

    root->addLayout(btnRow);

    // 背后黑色矩形约 20 秒转一圈（18°/s，30ms 步进 0.54°）。
    m_spinTimer = new QTimer(this);
    m_spinTimer->setInterval(30);
    connect(m_spinTimer, &QTimer::timeout, this, [this] {
        m_spinAngle = std::fmod(m_spinAngle + 0.54, 360.0);
        update();
    });
}

void TitleView::showEvent(QShowEvent *evt)
{
    QWidget::showEvent(evt);
    if (m_spinTimer != nullptr && !m_spinTimer->isActive())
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

void TitleView::openLoadDialog()
{
    closeLoadDialog();

    m_loadPopup = new QWidget(this);
    m_loadPopup->setGeometry(rect());
    m_loadPopup->setStyleSheet(
        "QWidget { background-color: rgba(0, 0, 0, 150); }"
        "QFrame#titleLoadCard {"
        "  background-color: rgba(8, 8, 10, 238);"
        "  border: 1.5px solid #e6e6e6;"
        "}"
        "QLabel#titleLoadTitle { color: #38e038; font-size: 24px; font-weight: 600; background: transparent; }"
        "QToolButton#titleLoadClose {"
        "  background: transparent; color: #f0f0f0; border: 1.5px solid #e6e6e6;"
        "  font-size: 16px; font-weight: 600;"
        "}"
        "QToolButton#titleLoadClose:hover { background-color: rgba(255, 255, 255, 35); }"
        "QPushButton[slotBtn=\"true\"] {"
        "  background-color: rgba(28, 28, 34, 210); color: #f0f0f0;"
        "  border: 1px solid #666666; padding: 8px 12px; text-align: left; font-size: 13px;"
        "}"
        "QPushButton[slotBtn=\"true\"]:hover {"
        "  background-color: rgba(54, 72, 54, 230); border-color: #7dff7d;"
        "}"
        "QPushButton[slotBtn=\"true\"]:disabled { color: #777777; border-color: #3a3a3a; }");

    auto *outer = new QVBoxLayout(m_loadPopup);
    outer->addStretch(1);
    auto *row = new QHBoxLayout();
    row->addStretch(1);

    auto *card = new QFrame(m_loadPopup);
    card->setObjectName(QStringLiteral("titleLoadCard"));
    card->setFixedWidth(320);

    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 12, 12, 18);
    cardLayout->setSpacing(10);

    auto *top = new QHBoxLayout();
    top->addStretch(1);
    auto *closeBtn = new QToolButton(card);
    closeBtn->setObjectName(QStringLiteral("titleLoadClose"));
    closeBtn->setText(QStringLiteral("✕"));
    closeBtn->setFixedSize(28, 28);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    connect(closeBtn, &QToolButton::clicked, this, &TitleView::closeLoadDialog);
    top->addWidget(closeBtn);
    cardLayout->addLayout(top);

    auto *title = new QLabel(QStringLiteral("读取进度"), card);
    title->setObjectName(QStringLiteral("titleLoadTitle"));
    title->setAlignment(Qt::AlignCenter);
    cardLayout->addWidget(title);

    auto addSlot = [&](const QString &label, const QString &path) {
        bool exists = false;
        auto *btn = new QPushButton(formatSlotLabel(label, path, &exists), card);
        btn->setProperty("slotBtn", true);
        btn->setEnabled(exists);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        connect(btn, &QPushButton::clicked, this, [this, path] {
            closeLoadDialog();
            emit loadSlotRequested(path);
        });
        cardLayout->addWidget(btn);
    };

    for (int slot = 1; slot <= 3; ++slot)
        addSlot(QStringLiteral("存档 %1").arg(slot), SaveGame::slotPath(slot));
    for (int i = 0; i < 3; ++i)
        addSlot(QStringLiteral("自动存档 %1").arg(i + 1), SaveGame::autoSavePath(i));

    row->addWidget(card);
    row->addStretch(1);
    outer->addLayout(row);
    outer->addStretch(1);

    m_loadPopup->show();
    m_loadPopup->raise();
}

void TitleView::closeLoadDialog()
{
    if (m_loadPopup == nullptr)
        return;
    m_loadPopup->deleteLater();
    m_loadPopup = nullptr;
}

QString TitleView::formatSlotLabel(const QString &title,
                                   const QString &path,
                                   bool *existsOut) const
{
    if (!QFileInfo::exists(path)) {
        if (existsOut != nullptr)
            *existsOut = false;
        return title + QStringLiteral("\n（空）");
    }

    QJsonObject root;
    if (!SaveGame::readFile(path, &root)) {
        if (existsOut != nullptr)
            *existsOut = false;
        return title + QStringLiteral("\n（存档损坏）");
    }

    if (existsOut != nullptr)
        *existsOut = true;

    const QString roomId = root.value(QStringLiteral("player"))
                               .toObject()
                               .value(QStringLiteral("room"))
                               .toString();
    QString roomName = roomId;
    if (m_roomNameResolver) {
        const QString resolved = m_roomNameResolver(roomId);
        if (!resolved.isEmpty())
            roomName = resolved;
    }
    if (roomName.isEmpty())
        roomName = QStringLiteral("未知区域");

    QString timeText = root.value(QStringLiteral("savedAt")).toString();
    const QDateTime dt = QDateTime::fromString(timeText, Qt::ISODate);
    if (dt.isValid())
        timeText = dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));

    return QStringLiteral("%1 · %2\n%3").arg(title, roomName, timeText);
}
