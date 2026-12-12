#include "cubeview.h"
#include "cubeart.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

class CubeCanvas : public QWidget
{
public:
    explicit CubeCanvas(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(CubeArt::canvasSize());
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
    }

    std::function<void(int)> cellActivated;
    std::function<void()> okActivated;

    void setState(int stage, const QVector<bool> &pressed)
    {
        m_stage = stage;
        m_pressed = pressed;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.drawImage(rect(), m_stage == 0 ? CubeArt::gridImage(m_pressed)
                                               : CubeArt::panelImage(m_stage == 2));
    }

    void mousePressEvent(QMouseEvent *evt) override
    {
        if (evt->button() != Qt::LeftButton) {
            QWidget::mousePressEvent(evt);
            return;
        }

        if (m_stage == 0) {
            for (int i = 0; i < CubeArt::ButtonCount; ++i) {
                if (!CubeArt::cellRect(i, QSizeF(size())).contains(evt->position()))
                    continue;
                if (cellActivated)
                    cellActivated(i);
                evt->accept();
                return;
            }
        } else if (CubeArt::okRect(QSizeF(size())).contains(evt->position())) {
            if (okActivated)
                okActivated();
            evt->accept();
            return;
        }
        evt->ignore();
    }

private:
    int m_stage = 0;
    QVector<bool> m_pressed;
};

CubeView::CubeView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName("cubeView");
    setStyleSheet(
        "QLabel#cubeFeedback {"
        "  color: #d8c7b6;"
        "  font-size: 13px;"
        "  background: transparent;"
        "}"
        "QToolButton#cubeClose {"
        "  background: transparent;"
        "  border: none;"
        "  color: #f0ece8;"
        "  font-size: 26px;"
        "}"
        "QToolButton#cubeClose:hover { color: #ffd15c; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *canvasRow = new QHBoxLayout();
    canvasRow->setContentsMargins(0, 0, 0, 0);
    canvasRow->addStretch(1);

    m_canvas = new CubeCanvas(this);
    m_canvas->cellActivated = [this](int index) { emitCell(index); };
    m_canvas->okActivated = [this] { emitOk(); };
    canvasRow->addWidget(m_canvas, 0, Qt::AlignCenter);
    canvasRow->addStretch(1);
    root->addLayout(canvasRow);
    root->addSpacing(2);

    m_feedback = new QLabel(this);
    m_feedback->setObjectName("cubeFeedback");
    m_feedback->setAlignment(Qt::AlignCenter);
    m_feedback->setFixedHeight(24);
    root->addWidget(m_feedback);
    root->addSpacing(4);

    auto *closeButton = new QToolButton(this);
    closeButton->setObjectName("cubeClose");
    closeButton->setText(QStringLiteral("▼"));
    closeButton->setToolTip(QStringLiteral("关闭 (Esc)"));
    closeButton->setFixedSize(48, 36);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setAutoRaise(true);
    connect(closeButton, &QToolButton::clicked,
            this, &OverlayContent::closeRequested);
    root->addWidget(closeButton, 0, Qt::AlignHCenter);
    root->addStretch(1);

    m_feedbackTimer = new QTimer(this);
    m_feedbackTimer->setSingleShot(true);
    connect(m_feedbackTimer, &QTimer::timeout, this, [this] {
        m_feedback->clear();
    });
}

QWidget *CubeView::appearanceWidget() const
{
    return m_canvas;
}

void CubeView::setState(int stage, const QVector<bool> &pressed)
{
    if (m_canvas != nullptr)
        m_canvas->setState(stage, pressed);
}

void CubeView::setFeedback(const QString &text, int durationMs)
{
    m_feedback->setText(text);
    m_feedbackTimer->stop();
    if (durationMs > 0)
        m_feedbackTimer->start(durationMs);
}

void CubeView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(CubeViewEvents::SetState)) {
        const int stage = event.payload.value(
            QString::fromLatin1(CubeViewEvents::Stage)).toInt();
        QVector<bool> pressed;
        const QVariantList values = event.payload.value(
            QString::fromLatin1(CubeViewEvents::Pressed)).toList();
        pressed.reserve(values.size());
        for (const QVariant &value : values)
            pressed.push_back(value.toBool());
        setState(stage, pressed);
        return;
    }
    if (event.type == QLatin1String(CubeViewEvents::Feedback)) {
        const QString text = event.payload.value(
            QString::fromLatin1(CubeViewEvents::Text)).toString();
        const int duration = event.payload.value(
            QString::fromLatin1(CubeViewEvents::DurationMs), 1200).toInt();
        setFeedback(text, duration);
        return;
    }

    PuzzleView::applyEvent(event);
}

void CubeView::emitCell(int index)
{
    emit viewEvent(PuzzleViewEvent{
        QString::fromLatin1(CubeViewEvents::Cell),
        {{QString::fromLatin1(CubeViewEvents::Index), index}}
    });
}

void CubeView::emitOk()
{
    emit viewEvent(PuzzleViewEvent{QString::fromLatin1(CubeViewEvents::Ok), {}});
}

void CubeView::activateKey(int number)
{
    if (!isVisible())
        return;
    if (number >= 1 && number <= CubeArt::ButtonCount)
        emitCell(number - 1);
    else if (number == 9)
        emitOk();
}

bool CubeView::handleContentKey(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_Return || evt->key() == Qt::Key_Enter) {
        emitOk();
        return true;
    }
    return PuzzleView::handleContentKey(evt);
}
