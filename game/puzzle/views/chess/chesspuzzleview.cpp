#include "chesspuzzleview.h"
#include "chessart.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

class ChessBoardCanvas : public QWidget
{
public:
    explicit ChessBoardCanvas(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(chessBoardSize());
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
    }

    std::function<void(int)> cellActivated;

    void setBoard(const QVector<int> &board)
    {
        m_board = board;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.drawImage(rect(), chessBoardImage(m_board));
    }

    void mousePressEvent(QMouseEvent *evt) override
    {
        if (evt->button() != Qt::LeftButton) {
            QWidget::mousePressEvent(evt);
            return;
        }

        for (int i = 0; i < 9; ++i) {
            if (chessCellRect(i, QSizeF(size())).contains(evt->position())) {
                if (cellActivated)
                    cellActivated(i);
                evt->accept();
                return;
            }
        }
        evt->ignore();
    }

private:
    QVector<int> m_board = QVector<int>(9, 0);
};

ChessPuzzleView::ChessPuzzleView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName("chessPuzzleView");
    setStyleSheet(
        "QToolButton#chessClose {"
        "  background: transparent;"
        "  border: none;"
        "  color: #f0ece8;"
        "  font-size: 26px;"
        "}"
        "QToolButton#chessClose:hover { color: #ffd15c; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *boardRow = new QHBoxLayout();
    boardRow->setContentsMargins(0, 0, 0, 0);
    boardRow->addStretch(1);

    m_boardWidget = new ChessBoardCanvas(this);
    m_boardWidget->cellActivated = [this](int index) {
        emitCell(index);
    };
    boardRow->addWidget(m_boardWidget, 0, Qt::AlignCenter);
    boardRow->addStretch(1);
    root->addLayout(boardRow);

    auto *closeButton = new QToolButton(this);
    closeButton->setObjectName("chessClose");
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
}

QWidget *ChessPuzzleView::appearanceWidget() const
{
    return m_boardWidget;
}

void ChessPuzzleView::setBoard(const QVector<int> &board)
{
    if (m_boardWidget != nullptr)
        m_boardWidget->setBoard(board);
}

void ChessPuzzleView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(ChessViewEvents::SetBoard)) {
        QVector<int> board;
        const QVariantList values = event.payload.value(
            QString::fromLatin1(ChessViewEvents::Board)).toList();
        board.reserve(values.size());
        for (const QVariant &value : values)
            board.push_back(value.toInt());
        setBoard(board);
        return;
    }

    PuzzleView::applyEvent(event);
}

void ChessPuzzleView::emitCell(int index)
{
    emit viewEvent(PuzzleViewEvent{
        QString::fromLatin1(ChessViewEvents::Cell),
        {{QString::fromLatin1(ChessViewEvents::Index), index}}
    });
}

void ChessPuzzleView::activateKey(int number)
{
    if (!isVisible() || number < 1 || number > 9)
        return;
    emitCell(number - 1);
}

bool ChessPuzzleView::handleContentKey(QKeyEvent *evt)
{
    if (evt->key() >= Qt::Key_1 && evt->key() <= Qt::Key_9) {
        activateKey(evt->key() - Qt::Key_0);
        return true;
    }
    return OverlayContent::handleContentKey(evt);
}
