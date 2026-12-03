#include "labpuzzle.h"

#include "labart.h"
#include "labview.h"

#include <algorithm>

QVector<int> labInitialBoard()
{
    // 参考图 1：B G H / F 空 E / A C D。
    return {2, 7, 8, 6, 0, 5, 1, 3, 4};
}

QVector<int> labTargetBoard()
{
    // 参考图 2：A B C / D 空 E / F G H。
    return {1, 2, 3, 4, 0, 5, 6, 7, 8};
}

LabPuzzle::LabPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_board(labInitialBoard())
{
}

bool LabPuzzle::isSolved() const
{
    return m_board == labTargetBoard();
}

bool LabPuzzle::moveTile(int index)
{
    if (index < 0 || index >= m_board.size())
        return false;
    const int blank = m_board.indexOf(0);
    if (blank < 0)
        return false;
    const int br = blank / 3;
    const int bc = blank % 3;
    const int r = index / 3;
    const int c = index % 3;
    if (std::abs(br - r) + std::abs(bc - c) != 1)
        return false;
    std::swap(m_board[blank], m_board[index]);
    return true;
}

void LabPuzzle::sendState(PuzzleView *view, bool solvedNow)
{
    if (view == nullptr)
        return;

    QVariantList board;
    for (int tile : m_board)
        board.push_back(tile);

    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(LabViewEvents::SetState),
        {{QString::fromLatin1(LabViewEvents::Board), board},
         {QString::fromLatin1(LabViewEvents::ReaderOpen), m_readerOpen}}
    });

    if (solvedNow) {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(LabViewEvents::Feedback),
            {{QString::fromLatin1(LabViewEvents::Text),
              QStringLiteral("机关解除，请刷卡。")},
             {QString::fromLatin1(LabViewEvents::DurationMs), 1800}}
        });
    }
}

PuzzleView *LabPuzzle::createView(QWidget *parent)
{
    auto *view = new LabView(parent);

    auto sendFeedback = [view](const QString &text) {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(LabViewEvents::Feedback),
            {{QString::fromLatin1(LabViewEvents::Text), text},
             {QString::fromLatin1(LabViewEvents::DurationMs), 1400}}
        });
    };

    connect(view, &PuzzleView::viewEvent, this,
            [this, view, sendFeedback](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(LabViewEvents::Slide)) {
            if (m_readerOpen)
                return;
            const int index = event.payload.value(
                QString::fromLatin1(LabViewEvents::Index)).toInt();
            if (!moveTile(index)) {
                sendFeedback(QStringLiteral("只能移动空位旁边的滑块。"));
                return;
            }
            const bool solvedNow = isSolved();
            if (solvedNow) {
                m_readerOpen = true;
                // 即使玩家在滑开动画中途关掉界面，世界里的面板也要变成刷卡器。
                applyWorldAppearance(sprite());
            }
            sendState(view, solvedNow);
            return;
        }

        if (event.type == QLatin1String(LabViewEvents::Reset)) {
            if (m_readerOpen)
                return;
            m_board = labInitialBoard();
            sendState(view, false);
            sendFeedback(QStringLiteral("已重置。"));
            return;
        }

        if (event.type == QLatin1String(LabViewEvents::Swipe)) {
            if (!m_readerOpen)
                return;
            const QString itemId = event.payload.value(
                QString::fromLatin1(LabViewEvents::ItemId)).toString();
            if (itemId != QStringLiteral("idcard")) {
                sendFeedback(QStringLiteral("这里只认临时门禁卡。"));
                return;
            }
            emit itemConsumed(itemId);
            finishPuzzle();
        }
    });

    sendState(view, false);
    if (m_readerOpen)
        sendFeedback(QStringLiteral("请刷卡。"));
    return view;
}

void LabPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(m_readerOpen ? LabArt::readerImage()
                                 : LabArt::gridPanelImage(m_board));
}

Puzzle *createLabPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new LabPuzzle(def, sprite);
}
