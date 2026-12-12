#include "labpuzzle.h"

#include "labart.h"
#include "labview.h"

#include <QJsonArray>
#include <algorithm>

QVector<int> labInitialBoard()
{
    return {2, 7, 8, 6, 0, 5, 1, 3, 4};
}

QVector<int> labTargetBoard()
{
    return {1, 2, 3, 4, 0, 5, 6, 7, 8};
}

LabPuzzle::LabPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_board(labInitialBoard())
    , m_readerOnly(def.config.value("readerOnly").toBool(false))
    , m_readerOpen(m_readerOnly)
    , m_event(def.config.value("event").toString(
          QStringLiteral("puzzle_6N_lab.solved")))
    , m_solvedText(def.config.value("solvedText").toString(
          QStringLiteral("门锁解除。")))
{
}

QString LabPuzzle::debugStateText() const
{
    return m_solved ? QStringLiteral("Solved") : QString();
}

void LabPuzzle::interact(const QString &)
{
    // 八数码阶段不需要门禁卡；只有滑块还原、刷卡器露出之后，
    // 刷卡/拖卡的操作才要求 idcard（由 view 的 swipe 事件检查）。
    if (m_solved)
        return;
    emit openViewRequested();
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
              QStringLiteral("需要刷卡。")},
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
            if (!m_readerOpen || m_solved)
                return;
            const QString itemId = event.payload.value(
                QString::fromLatin1(LabViewEvents::ItemId)).toString();
            if (itemId != QStringLiteral("idcard")) {
                sendFeedback(QStringLiteral("这里只认临时门禁卡。"));
                return;
            }
            m_solved = true;
            emit itemConsumed(itemId);
            emit closeViewRequested();
            if (!m_event.isEmpty())
                emit eventPublished(m_event);
            if (!m_solvedText.isEmpty())
                emit noticeRequested(m_solvedText);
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

QJsonObject LabPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("solved"), m_solved);
    QJsonArray board;
    for (int tile : m_board)
        board.append(tile);
    state.insert(QStringLiteral("board"), board);
    state.insert(QStringLiteral("readerOpen"), m_readerOpen);
    return state;
}

bool LabPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    const QJsonArray board = state.value(QStringLiteral("board")).toArray();
    if (board.size() != 9) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("华容道盘面大小不是 9。");
        return false;
    }
    QVector<int> restored(9, -1);
    QVector<bool> seen(9, false);
    for (int i = 0; i < 9; ++i) {
        const int tile = board.at(i).toInt(-1);
        if (tile < 0 || tile > 8 || seen[tile]) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("华容道盘面包含非法/重复滑块。");
            return false;
        }
        seen[tile] = true;
        restored[i] = tile;
    }
    m_board = restored;
    m_readerOpen = m_readerOnly || state.value(QStringLiteral("readerOpen")).toBool(false);
    m_solved = state.value(QStringLiteral("solved")).toBool(false);
    return true;
}

QImage initialLabImage(const PuzzleDef &def)
{
    if (def.config.value("readerOnly").toBool(false))
        return LabArt::readerImage();
    return LabArt::gridPanelImage(labInitialBoard());
}

Puzzle *createLabPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new LabPuzzle(def, sprite);
}
