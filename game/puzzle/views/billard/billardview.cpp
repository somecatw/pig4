#include "billardview.h"
#include "billardart.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QVBoxLayout>

class BillardPanel : public QWidget
{
    Q_OBJECT
public:
    explicit BillardPanel(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(BillardArt::PanelSize, BillardArt::PanelSize);
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
    }

    void setWords(const QStringList &words)
    {
        m_words = words;
        update();
    }

    void setFlash(int row, int col)
    {
        m_flashRow = row;
        m_flashCol = col;
        update();
    }

    QString letterAt(int row, int col) const
    {
        if (col >= 0 && col < m_words.size() && row >= 0 && row < m_words[col].size())
            return m_words[col].mid(row, 1);
        return {};
    }

signals:
    void cellClicked(int row, int col);

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        BillardArt::paintPanel(p, QRectF(rect()), m_words,
                               m_flashRow, m_flashCol,
                               m_hoverRow, m_hoverCol);
    }

    void mouseMoveEvent(QMouseEvent *evt) override
    {
        int hr = -1, hc = -1;
        hitTest(evt->position(), hr, hc);
        if (hr != m_hoverRow || hc != m_hoverCol) {
            m_hoverRow = hr;
            m_hoverCol = hc;
            update();
        }
    }

    void leaveEvent(QEvent *) override
    {
        if (m_hoverRow != -1 || m_hoverCol != -1) {
            m_hoverRow = -1;
            m_hoverCol = -1;
            update();
        }
    }

    void mousePressEvent(QMouseEvent *evt) override
    {
        if (evt->button() != Qt::LeftButton)
            return;
        int r = -1, c = -1;
        if (hitTest(evt->position(), r, c))
            emit cellClicked(r, c);
    }

private:
    bool hitTest(const QPointF &pos, int &outRow, int &outCol) const
    {
        const QRectF panelRect(rect());
        for (int r = 0; r < BillardArt::GridSize; ++r) {
            for (int c = 0; c < BillardArt::GridSize; ++c) {
                if (BillardArt::cellRect(r, c, panelRect).contains(pos)) {
                    outRow = r;
                    outCol = c;
                    return true;
                }
            }
        }
        return false;
    }

    QStringList m_words;
    int m_flashRow = -1;
    int m_flashCol = -1;
    int m_hoverRow = -1;
    int m_hoverCol = -1;
};

BillardPuzzleView::BillardPuzzleView(QWidget *parent)
    : PuzzleView(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet(QStringLiteral("background-color: rgba(8, 9, 12, 220);"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->addStretch(1);

    m_panel = new BillardPanel(this);
    layout->addWidget(m_panel, 0, Qt::AlignCenter);
    layout->addStretch(1);

    m_flashTimer = new QTimer(this);
    m_flashTimer->setSingleShot(true);
    connect(m_flashTimer, &QTimer::timeout, this, [this] {
        m_panel->setFlash(-1, -1);
    });

    connect(m_panel, &BillardPanel::cellClicked, this, [this](int row, int col) {
        m_panel->setFlash(row, col);
        m_flashTimer->start(260);
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(BillardViewEvents::Click),
            {{QString::fromLatin1(BillardViewEvents::Row), row},
             {QString::fromLatin1(BillardViewEvents::Col), col},
             {QString::fromLatin1(BillardViewEvents::Letter), m_panel->letterAt(row, col)}}
        });
    });
}

QWidget *BillardPuzzleView::appearanceWidget() const
{
    return m_panel;
}

void BillardPuzzleView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(BillardViewEvents::SetWords)) {
        m_panel->setWords(
            event.payload.value(QString::fromLatin1(BillardViewEvents::Words)).toStringList());
    }
}

void BillardPuzzleView::keyPressEvent(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_Escape) {
        emit closeRequested();
        evt->accept();
        return;
    }
    PuzzleView::keyPressEvent(evt);
}

#include "billardview.moc"
