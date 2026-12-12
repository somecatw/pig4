#include "fourcolorview.h"
#include "fourcolorart.h"
#include "6wcolor/colorboardart.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>

class FourColorPanel : public QWidget
{
    Q_OBJECT
public:
    explicit FourColorPanel(QWidget *parent = nullptr)
        : QWidget(parent)
        , m_board{4, 3, 1, 1, 5, 1, 1, 7, 6}
        , m_colors(ColorBoardArt::defaultDigitColors())
    {
        setFixedSize(FourColorArt::PanelSize, FourColorArt::PanelSize);
        setMouseTracking(true);
    }

    void setState(const QVector<int> &board, const QList<QColor> &colors)
    {
        m_board = board;
        m_colors = colors;
        update();
    }

signals:
    void cellClicked(int index);

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        FourColorArt::paintPanel(p, QRectF(rect()), m_board, m_colors, m_hoverIndex);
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
        for (int i = 0; i < FourColorArt::CellCount; ++i) {
            if (FourColorArt::isEditableCell(i)
                && FourColorArt::cellRect(i, panelRect).contains(pos))
                return i;
        }
        return -1;
    }

    QVector<int> m_board;
    QList<QColor> m_colors;
    int m_hoverIndex = -1;
};

FourColorPuzzleView::FourColorPuzzleView(QWidget *parent)
    : PuzzleView(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet(QStringLiteral("background-color: rgba(8, 9, 12, 220);"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->addStretch(1);

    m_panel = new FourColorPanel(this);
    layout->addWidget(m_panel, 0, Qt::AlignCenter);
    layout->addStretch(1);

    connect(m_panel, &FourColorPanel::cellClicked, this, [this](int index) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(FourColorViewEvents::Increment),
            {{QString::fromLatin1(FourColorViewEvents::Index), index}}
        });
    });
}

QWidget *FourColorPuzzleView::appearanceWidget() const
{
    return m_panel;
}

void FourColorPuzzleView::activateKey(int number)
{
    if (number < 1 || number > FourColorArt::CellCount)
        return;
    const int index = number - 1;
    if (!FourColorArt::isEditableCell(index))
        return;
    emit viewEvent(PuzzleViewEvent{
        QString::fromLatin1(FourColorViewEvents::Increment),
        {{QString::fromLatin1(FourColorViewEvents::Index), index}}
    });
}

void FourColorPuzzleView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type != QLatin1String(FourColorViewEvents::SetState))
        return;

    const QVariantList rawBoard = event.payload.value(
        QString::fromLatin1(FourColorViewEvents::Board)).toList();
    QVector<int> board(9, 1);
    for (int i = 0; i < qMin(rawBoard.size(), 9); ++i)
        board[i] = rawBoard.at(i).toInt();

    const QStringList rawColors = event.payload.value(
        QString::fromLatin1(FourColorViewEvents::Colors)).toStringList();
    QList<QColor> colors;
    for (const QString &hex : rawColors)
        colors.push_back(QColor(hex));
    if (colors.size() != ColorBoardArt::DigitCount)
        colors = ColorBoardArt::defaultDigitColors();

    m_panel->setState(board, colors);
    emit appearanceChanged(FourColorArt::panelImage(board, colors));
}

void FourColorPuzzleView::keyPressEvent(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_Escape) {
        emit closeRequested();
        evt->accept();
        return;
    }
    PuzzleView::keyPressEvent(evt);
}

#include "fourcolorview.moc"
