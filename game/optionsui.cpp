#include "optionsui.h"
#include "savegame.h"

#include <QCheckBox>
#include <QDateTime>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

OptionsOverlay::OptionsOverlay(RoomNameResolver roomNameResolver,
                               QWidget *parent)
    : OverlayContent(parent)
    , m_roomNameResolver(std::move(roomNameResolver))
{
    setObjectName(QStringLiteral("optionsOverlay"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        "QWidget#optionsOverlay { background: transparent; }"
        "QFrame#optionsCard {"
        "  background-color: rgba(6, 6, 8, 228);"
        "  border: 1.5px solid #e6e6e6;"
        "}"
        "QLabel#optionsTitle {"
        "  color: #38e038;"
        "  font-size: 26px;"
        "  font-weight: 600;"
        "}"
        "QToolButton#optionsClose {"
        "  background: transparent;"
        "  color: #f0f0f0;"
        "  border: 1.5px solid #e6e6e6;"
        "  font-size: 18px;"
        "  font-weight: 600;"
        "}"
        "QToolButton#optionsClose:hover { background-color: rgba(255, 255, 255, 35); }"
        "QPushButton[optItem=\"true\"] {"
        "  background: transparent;"
        "  color: #f2f2f2;"
        "  border: none;"
        "  font-size: 20px;"
        "  padding: 6px 12px;"
        "}"
        "QPushButton[optItem=\"true\"]:hover { color: #7dff7d; }"
        "QLabel[optRowLabel=\"true\"] {"
        "  color: #f2f2f2;"
        "  font-size: 20px;"
        "}"
        "QCheckBox[optCheck=\"true\"]::indicator {"
        "  width: 18px;"
        "  height: 18px;"
        "  border: 1px solid #888888;"
        "  background-color: #c8c8c8;"
        "}"
        "QCheckBox[optCheck=\"true\"]::indicator:checked {"
        "  background-color: #d8d8d8;"
        "}"
        "QPushButton[slotBtn=\"true\"] {"
        "  background-color: rgba(28, 28, 34, 210);"
        "  color: #f0f0f0;"
        "  border: 1px solid #666666;"
        "  padding: 8px 12px;"
        "  text-align: left;"
        "  font-size: 13px;"
        "}"
        "QPushButton[slotBtn=\"true\"]:hover {"
        "  background-color: rgba(54, 72, 54, 230);"
        "  border-color: #7dff7d;"
        "}"
        "QPushButton[slotBtn=\"true\"]:disabled {"
        "  color: #777777;"
        "  border-color: #3a3a3a;"
        "}");

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addStretch(1);

    auto *centerRow = new QHBoxLayout();
    centerRow->addStretch(1);

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("optionsCard"));
    card->setFixedWidth(300);
    card->setMinimumHeight(400);

    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 12, 12, 18);
    cardLayout->setSpacing(8);

    auto *topBar = new QHBoxLayout();
    topBar->setContentsMargins(0, 0, 0, 0);
    topBar->addStretch(1);
    auto *closeBtn = new QToolButton(card);
    closeBtn->setObjectName(QStringLiteral("optionsClose"));
    closeBtn->setText(QStringLiteral("✕"));
    closeBtn->setFixedSize(30, 30);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    connect(closeBtn, &QToolButton::clicked, this, &OverlayContent::closeRequested);
    topBar->addWidget(closeBtn);
    cardLayout->addLayout(topBar);

    m_stack = new QStackedWidget(card);
    cardLayout->addWidget(m_stack, 1);

    // Page 0: 选项主菜单
    auto *mainPage = new QWidget(m_stack);
    auto *mainLayout = new QVBoxLayout(mainPage);
    mainLayout->setContentsMargins(8, 0, 14, 8);
    mainLayout->setSpacing(14);

    auto *title = new QLabel(QStringLiteral("选项"), mainPage);
    title->setObjectName(QStringLiteral("optionsTitle"));
    title->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(title);
    mainLayout->addSpacing(8);

    auto addActionButton = [&](const QString &text, auto slot) {
        auto *btn = new QPushButton(text, mainPage);
        btn->setProperty("optItem", true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        connect(btn, &QPushButton::clicked, this, slot);
        mainLayout->addWidget(btn, 0, Qt::AlignHCenter);
        return btn;
    };

    addActionButton(QStringLiteral("保存游戏"), &OptionsOverlay::showSavePage);
    addActionButton(QStringLiteral("读取游戏"), &OptionsOverlay::showLoadPage);

    auto addCheckRow = [&](const QString &labelText, bool checked) {
        auto *row = new QHBoxLayout();
        row->setSpacing(16);
        row->addStretch(1);
        auto *lbl = new QLabel(labelText, mainPage);
        lbl->setProperty("optRowLabel", true);
        auto *chk = new QCheckBox(mainPage);
        chk->setProperty("optCheck", true);
        chk->setChecked(checked);
        chk->setFocusPolicy(Qt::NoFocus);
        chk->setCursor(Qt::PointingHandCursor);
        row->addWidget(lbl);
        row->addWidget(chk);
        row->addStretch(1);
        mainLayout->addLayout(row);
        return chk;
    };

    m_sfxCheck = addCheckRow(QStringLiteral("音效"), true);
    m_bgmCheck = addCheckRow(QStringLiteral("音乐"), true);
    m_tipsCheck = addCheckRow(QStringLiteral("提示框"), false);

    addActionButton(QStringLiteral("退出游戏"), &OptionsOverlay::quitRequested);
    mainLayout->addStretch(1);

    // Page 1: 保存/读取槽位列表
    auto *slotPage = new QWidget(m_stack);
    auto *slotLayout = new QVBoxLayout(slotPage);
    slotLayout->setContentsMargins(4, 0, 10, 4);
    slotLayout->setSpacing(10);

    m_slotTitle = new QLabel(QStringLiteral("保存游戏"), slotPage);
    m_slotTitle->setObjectName(QStringLiteral("optionsTitle"));
    m_slotTitle->setAlignment(Qt::AlignCenter);
    slotLayout->addWidget(m_slotTitle);

    m_slotListLayout = new QVBoxLayout();
    m_slotListLayout->setSpacing(8);
    slotLayout->addLayout(m_slotListLayout);
    slotLayout->addStretch(1);

    auto *backBtn = new QPushButton(QStringLiteral("返回"), slotPage);
    backBtn->setProperty("optItem", true);
    backBtn->setCursor(Qt::PointingHandCursor);
    backBtn->setFocusPolicy(Qt::NoFocus);
    connect(backBtn, &QPushButton::clicked, this, &OptionsOverlay::showMainPage);
    slotLayout->addWidget(backBtn, 0, Qt::AlignHCenter);

    m_stack->addWidget(mainPage);
    m_stack->addWidget(slotPage);

    centerRow->addWidget(card);
    centerRow->addStretch(1);
    outer->addLayout(centerRow);
    outer->addStretch(1);

    showMainPage();
}

void OptionsOverlay::showMainPage()
{
    m_stack->setCurrentIndex(0);
}

void OptionsOverlay::showSavePage()
{
    m_slotMode = SlotMode::Save;
    m_slotTitle->setText(QStringLiteral("保存游戏"));
    rebuildSlotList(SlotMode::Save);
    m_stack->setCurrentIndex(1);
}

void OptionsOverlay::showLoadPage()
{
    m_slotMode = SlotMode::Load;
    m_slotTitle->setText(QStringLiteral("读取游戏"));
    rebuildSlotList(SlotMode::Load);
    m_stack->setCurrentIndex(1);
}

void OptionsOverlay::rebuildSlotList(SlotMode mode)
{
    while (QLayoutItem *item = m_slotListLayout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }

    auto addSlot = [&](const QString &title, const QString &path) {
        bool exists = false;
        const QString text = formatSlotLabel(title, path, &exists);
        auto *btn = new QPushButton(text, this);
        btn->setProperty("slotBtn", true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        if (mode == SlotMode::Load && !exists)
            btn->setEnabled(false);
        connect(btn, &QPushButton::clicked, this, [this, mode, path] {
            if (mode == SlotMode::Save)
                emit saveSlotRequested(path);
            else
                emit loadSlotRequested(path);
        });
        m_slotListLayout->addWidget(btn);
    };

    for (int slot = 1; slot <= 3; ++slot)
        addSlot(QStringLiteral("存档 %1").arg(slot), SaveGame::slotPath(slot));

    if (mode == SlotMode::Load) {
        for (int i = 0; i < 3; ++i)
            addSlot(QStringLiteral("自动存档 %1").arg(i + 1),
                    SaveGame::autoSavePath(i));
    }
}

QString OptionsOverlay::formatSlotLabel(const QString &title,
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

bool OptionsOverlay::handleContentKey(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_Escape && !evt->isAutoRepeat()) {
        if (m_stack->currentIndex() != 0)
            showMainPage();
        else
            emit closeRequested();
        return true;
    }
    return OverlayContent::handleContentKey(evt);
}
