#include "optionsui.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

OptionsOverlay::OptionsOverlay(double mouseSensitivity, int fpsLimit,
                               QWidget *parent)
    : OverlayContent(parent)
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
        "QCheckBox#debugCheck { color: #f2f2f2; font-size: 20px; spacing: 16px; }"
        "QCheckBox#debugCheck::indicator { width: 20px; height: 20px; }"
        "QLabel[optValue=\"true\"] {"
        "  color: #b8b8c2;"
        "  font-size: 14px;"
        "}"
        "QSlider::groove:horizontal {"
        "  height: 4px; background: #4a4a52; border-radius: 2px; }"
        "QSlider::sub-page:horizontal {"
        "  background: #7dff7d; border-radius: 2px; }"
        "QSlider::handle:horizontal {"
        "  width: 12px; margin: -5px 0; border-radius: 6px;"
        "  background: #e0e0e4; }"
        "QComboBox {"
        "  background: #181818; color: #f0f0f0; border: 1px solid #555555;"
        "  padding: 1px 6px; }"
        "QComboBox QAbstractItemView {"
        "  background: #181818; color: #f0f0f0;"
        "  selection-background-color: #364836; }");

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

    auto *mainLayout = new QVBoxLayout();
    mainLayout->setContentsMargins(8, 0, 14, 8);
    mainLayout->setSpacing(14);

    auto *title = new QLabel(QStringLiteral("选项"), card);
    title->setObjectName(QStringLiteral("optionsTitle"));
    title->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(title);
    mainLayout->addSpacing(8);

    auto addActionButton = [&](const QString &text, auto slot) {
        auto *btn = new QPushButton(text, card);
        btn->setProperty("optItem", true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        connect(btn, &QPushButton::clicked, this, slot);
        mainLayout->addWidget(btn, 0, Qt::AlignHCenter);
        return btn;
    };

    addActionButton(QStringLiteral("存档 / 读档"), [this] {
        emit timelineRequested();
    });

    auto addSettingRow = [&](const QString &labelText) {
        auto *row = new QHBoxLayout();
        row->setSpacing(8);
        row->addStretch(1);
        auto *lbl = new QLabel(labelText, card);
        lbl->setProperty("optRowLabel", true);
        row->addWidget(lbl);
        return row;
    };

    auto *sensRow = addSettingRow(QStringLiteral("灵敏度"));
    m_sensitivitySlider = new QSlider(Qt::Horizontal, card);
    m_sensitivitySlider->setRange(20, 300);
    m_sensitivitySlider->setSingleStep(10);
    m_sensitivitySlider->setPageStep(20);
    m_sensitivitySlider->setValue(qRound(mouseSensitivity * 100.0));
    m_sensitivitySlider->setFixedWidth(110);
    m_sensitivitySlider->setFocusPolicy(Qt::NoFocus);
    m_sensitivitySlider->setCursor(Qt::PointingHandCursor);
    sensRow->addWidget(m_sensitivitySlider);
    m_sensitivityValue = new QLabel(card);
    m_sensitivityValue->setProperty("optValue", true);
    m_sensitivityValue->setFixedWidth(40);
    m_sensitivityValue->setText(
        QString::number(m_sensitivitySlider->value() / 100.0, 'f', 1)
        + QStringLiteral("×"));
    sensRow->addWidget(m_sensitivityValue);
    sensRow->addStretch(1);
    mainLayout->addLayout(sensRow);
    connect(m_sensitivitySlider, &QSlider::valueChanged, this,
            [this](int value) {
        const double sensitivity = value / 100.0;
        m_sensitivityValue->setText(QString::number(sensitivity, 'f', 1)
                                    + QStringLiteral("×"));
        emit sensitivityChanged(sensitivity);
    });

    auto *fpsRow = addSettingRow(QStringLiteral("帧率上限"));
    m_fpsCombo = new QComboBox(card);
    m_fpsCombo->addItem(QStringLiteral("60"), 60);
    m_fpsCombo->addItem(QStringLiteral("120"), 120);
    m_fpsCombo->addItem(QStringLiteral("不限"), 0);
    m_fpsCombo->setFixedWidth(90);
    m_fpsCombo->setFocusPolicy(Qt::NoFocus);
    m_fpsCombo->setCursor(Qt::PointingHandCursor);
    const int fpsIndex = m_fpsCombo->findData(fpsLimit);
    if (fpsIndex >= 0)
        m_fpsCombo->setCurrentIndex(fpsIndex);
    fpsRow->addWidget(m_fpsCombo);
    fpsRow->addStretch(1);
    mainLayout->addLayout(fpsRow);
    connect(m_fpsCombo, &QComboBox::currentIndexChanged, this,
            [this](int index) {
        emit fpsLimitChanged(m_fpsCombo->itemData(index).toInt());
    });


    m_debugCheck = new QCheckBox(QStringLiteral("调试信息（F3）"), card);
    m_debugCheck->setObjectName(QStringLiteral("debugCheck"));
    m_debugCheck->setLayoutDirection(Qt::RightToLeft);
    m_debugCheck->setMinimumHeight(32);
    m_debugCheck->setFocusPolicy(Qt::NoFocus);
    m_debugCheck->setCursor(Qt::PointingHandCursor);
    mainLayout->addWidget(m_debugCheck, 0, Qt::AlignHCenter);
    connect(m_debugCheck, &QCheckBox::toggled, this, &OptionsOverlay::debugInfoChanged);

    auto addCheckRow = [&](const QString &labelText, bool checked) {
        auto *row = new QHBoxLayout();
        row->setSpacing(16);
        row->addStretch(1);
        auto *lbl = new QLabel(labelText, card);
        lbl->setProperty("optRowLabel", true);
        auto *chk = new QCheckBox(card);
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

    cardLayout->addLayout(mainLayout, 1);

    centerRow->addWidget(card);
    centerRow->addStretch(1);
    outer->addLayout(centerRow);
    outer->addStretch(1);
}

void OptionsOverlay::setDebugInfoChecked(bool enabled)
{
    const QSignalBlocker blocker(m_debugCheck);
    m_debugCheck->setChecked(enabled);
}
