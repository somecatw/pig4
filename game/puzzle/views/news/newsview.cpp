#include "newsview.h"
#include "newsart.h"

#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>
#include <functional>

class NewsCanvas : public QWidget
{
public:
    explicit NewsCanvas(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(News::CanvasWidth, News::CanvasHeight);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
    }

    std::function<void(int)> pressRequested;

    void setState(int northIndex, bool solved, const QVector<int> &pressed)
    {
        m_north = northIndex;
        m_solved = solved;
        m_pressed = pressed;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.drawImage(rect(), News::panelImage(m_north, m_solved, m_pressed));
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (m_solved || event->button() != Qt::LeftButton)
            return;
        const int index = News::boltAt(event->position());
        if (index < 0 || m_pressed.contains(index))
            return;
        m_pressed.append(index);
        update();
        if (pressRequested)
            pressRequested(index);
    }

private:
    int m_north = 0;
    bool m_solved = false;
    QVector<int> m_pressed;
};

NewsView::NewsView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName("newsView");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->addStretch(1);

    m_canvas = new NewsCanvas(this);
    m_canvas->pressRequested = [this](int index) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(NewsViewEvents::Press),
            {{QString::fromLatin1(NewsViewEvents::Index), index}}
        });
    };
    row->addWidget(m_canvas, 0, Qt::AlignCenter);
    row->addStretch(1);
    root->addLayout(row);
    root->addStretch(1);
}

QWidget *NewsView::appearanceWidget() const
{
    return m_canvas;
}

void NewsView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type != QLatin1String(NewsViewEvents::State)) {
        PuzzleView::applyEvent(event);
        return;
    }

    const int north = event.payload.value(
        QString::fromLatin1(NewsViewEvents::NorthIndex), 0).toInt();
    const bool solved = event.payload.value(
        QString::fromLatin1(NewsViewEvents::Solved)).toBool();
    QVector<int> pressed;
    for (const QVariant &value : event.payload.value(
             QString::fromLatin1(NewsViewEvents::Pressed)).toList()) {
        pressed.append(value.toInt());
    }
    if (m_canvas != nullptr)
        m_canvas->setState(north, solved, pressed);
}
