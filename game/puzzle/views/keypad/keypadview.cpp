#include "keypadview.h"
#include "keypadart.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

class KeypadPanel : public QWidget
{
public:
    explicit KeypadPanel(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(356, 356);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.drawImage(rect(), keypadPuzzleImage());
    }
};

} // namespace

KeypadPuzzleView::KeypadPuzzleView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName("keypadPuzzleView");
    setStyleSheet(
        "QToolButton#puzzleKey {"
        "  background: transparent;"
        "  border: none;"
        "}"
        "QToolButton#puzzleKey:hover {"
        "  background: rgba(255, 255, 255, 30);"
        "  border: 2px solid rgba(255, 240, 228, 180);"
        "}"
        "QToolButton#puzzleKey:pressed { background: rgba(0, 0, 0, 80); }"
        "QLabel#puzzleFeedback {"
        "  color: #c9b5a5;"
        "  font-size: 12px;"
        "  background: transparent;"
        "}"
        "QToolButton#puzzleClose {"
        "  background: transparent;"
        "  border: none;"
        "  color: #f0ece8;"
        "  font-size: 26px;"
        "}"
        "QToolButton#puzzleClose:hover { color: #ffd15c; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *panelRow = new QHBoxLayout();
    panelRow->setContentsMargins(0, 0, 0, 0);
    panelRow->addStretch(1);

    auto *panel = new KeypadPanel(this);
    m_panel = panel;
    auto *grid = new QGridLayout(panel);
    grid->setContentsMargins(18, 18, 18, 18);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(10);
    for (int i = 0; i < 9; ++i) {
        auto *key = new QToolButton(panel);
        key->setObjectName("puzzleKey");
        key->setText(QString());
        key->setAccessibleName(QString::number(i + 1));
        key->setToolButtonStyle(Qt::ToolButtonTextOnly);
        key->setFixedSize(100, 100);
        key->setFocusPolicy(Qt::NoFocus);
        key->setCursor(Qt::PointingHandCursor);
        connect(key, &QToolButton::clicked, this, [this, i] {
            emit viewEvent(PuzzleViewEvent{
                QString::fromLatin1(KeypadViewEvents::Digit),
                {{QString::fromLatin1(KeypadViewEvents::Value), i + 1}}
            });
        });
        m_keys[i] = key;
        grid->addWidget(key, i / 3, i % 3);
    }

    panelRow->addWidget(panel, 0, Qt::AlignCenter);
    panelRow->addStretch(1);
    root->addLayout(panelRow);
    root->addSpacing(2);

    m_feedback = new QLabel(this);
    m_feedback->setObjectName("puzzleFeedback");
    m_feedback->setAlignment(Qt::AlignCenter);
    m_feedback->setFixedHeight(22);
    root->addWidget(m_feedback);
    root->addSpacing(4);

    auto *closeButton = new QToolButton(this);
    closeButton->setObjectName("puzzleClose");
    closeButton->setText(QStringLiteral("▼"));
    closeButton->setToolTip(QStringLiteral("关闭 (Esc)"));
    closeButton->setFixedSize(48, 36);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setAutoRaise(true);
    connect(closeButton, &QToolButton::clicked, this, &PuzzleView::closeRequested);
    root->addWidget(closeButton, 0, Qt::AlignHCenter);
    root->addStretch(1);

    m_feedbackTimer = new QTimer(this);
    m_feedbackTimer->setSingleShot(true);
    connect(m_feedbackTimer, &QTimer::timeout, this, [this] {
        m_feedback->clear();
    });
}

void KeypadPuzzleView::setFeedback(const QString &text, int durationMs)
{
    m_feedback->setText(text);
    m_feedbackTimer->stop();
    if (durationMs > 0)
        m_feedbackTimer->start(durationMs);
}

void KeypadPuzzleView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(KeypadViewEvents::Feedback)) {
        const QString text = event.payload.value(
            QString::fromLatin1(KeypadViewEvents::Text)).toString();
        const int duration = event.payload.value(
            QString::fromLatin1(KeypadViewEvents::DurationMs), 900).toInt();
        setFeedback(text, duration);
        return;
    }

    PuzzleView::applyEvent(event);
}

void KeypadPuzzleView::activateKey(int number)
{
    if (number < 1 || number > 9 || !isVisible())
        return;
    m_keys[number - 1]->click();
}

void KeypadPuzzleView::keyPressEvent(QKeyEvent *evt)
{
    if (evt->key() >= Qt::Key_1 && evt->key() <= Qt::Key_9) {
        activateKey(evt->key() - Qt::Key_0);
        evt->accept();
        return;
    }
    PuzzleView::keyPressEvent(evt);
}
