#include "gymview.h"
#include "gymart.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>

class GymPanel : public QWidget
{
    Q_OBJECT
public:
    explicit GymPanel(QWidget *parent = nullptr)
        : QWidget(parent)
        , m_board{4, 3, 1, 1, 5, 1, 1, 7, 6}
    {
        setFixedSize(GymArt::PanelSize, GymArt::PanelSize);
        setMouseTracking(true);
    }

    void setBoard(const QVector<int> &board)
    {
        m_board = board;
        update();
    }

signals:
    void cellClicked(int index);

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        GymArt::paintPanel(p, QRectF(rect()), m_board, m_hoverIndex);
    }

    void mouseMoveEvent(QMouseEvent *evt) override
    {
        const int idx = hitCell(evt->position());
        if (idx != m_hoverIndex) {
            m_hoverIndex = idx;
            setCursor(idx >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
            update();
        }
    }

    void leaveEvent(QEvent *) override
    {
        if (m_hoverIndex != -1) {
            m_hoverIndex = -1;
            setCursor(Qt::ArrowCursor);
            update();
        }
    }

    void mousePressEvent(QMouseEvent *evt) override
    {
        if (evt->button() != Qt::LeftButton)
            return;
        const int idx = hitCell(evt->position());
        if (idx >= 0)
            emit cellClicked(idx);
    }

private:
    int hitCell(const QPointF &pos) const
    {
        const QRectF panelRect(rect());
        for (int i = 0; i < GymArt::GridSize * GymArt::GridSize; ++i) {
            if (GymArt::isEditableCell(i) && GymArt::cellRect(i, panelRect).contains(pos))
                return i;
        }
        return -1;
    }

    QVector<int> m_board;
    int m_hoverIndex = -1;
};

GymPuzzleView::GymPuzzleView(QWidget *parent)
    : PuzzleView(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet(QStringLiteral("background-color: rgba(8, 9, 12, 220);"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->addStretch(1);

    m_panel = new GymPanel(this);
    layout->addWidget(m_panel, 0, Qt::AlignCenter);
    layout->addStretch(1);

    connect(m_panel, &GymPanel::cellClicked, this, [this](int index) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(GymViewEvents::Increment),
            {{QString::fromLatin1(GymViewEvents::Index), index}}
        });
    });
}

QWidget *GymPuzzleView::appearanceWidget() const
{
    return m_panel;
}

void GymPuzzleView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(GymViewEvents::SetBoard)) {
        const QVariantList raw = event.payload.value(
            QString::fromLatin1(GymViewEvents::Board)).toList();
        QVector<int> board(9, 1);
        for (int i = 0; i < qMin(raw.size(), 9); ++i)
            board[i] = raw.at(i).toInt();
        m_panel->setBoard(board);
        emit appearanceChanged(GymArt::panelImage(board));
    }
}

void GymPuzzleView::keyPressEvent(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_Escape) {
        emit closeRequested();
        evt->accept();
        return;
    }
    PuzzleView::keyPressEvent(evt);
}

#include "gymview.moc"
