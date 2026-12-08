#include "lifesongpuzzle.h"

#include "lifesongart.h"
#include "lifesongview.h"

#include <QJsonArray>

namespace {

const QString kPinkShard = QStringLiteral("shard_pink");
const QString kOrangeShard = QStringLiteral("shard_orange");

QString shardName(const QString &id)
{
    if (id == kPinkShard)
        return QStringLiteral("粉色碎片");
    if (id == kOrangeShard)
        return QStringLiteral("橙色碎片");
    return id;
}

} // namespace

LifesongPuzzle::LifesongPuzzle(const PuzzleDef &def, MeshActor *sprite,
                               QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_solution(def.config.value("solution").toString(QStringLiteral("2041")))
    , m_event(def.config.value("event").toString(
          QStringLiteral("puzzle_lifesong.solved")))
    , m_solvedText(def.config.value("solvedText").toString(
          QStringLiteral("门锁解除。")))
{
}

QString LifesongPuzzle::debugStateText() const
{
    return m_solved ? QStringLiteral("Solved") : QString();
}

void LifesongPuzzle::sendState(PuzzleView *view)
{
    if (view == nullptr)
        return;

    QVariantList digits;
    for (int digit : m_digits)
        digits.push_back(digit);

    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(LifesongViewEvents::SetState),
        {{QString::fromLatin1(LifesongViewEvents::TopShard), m_topShard},
         {QString::fromLatin1(LifesongViewEvents::BottomShard), m_bottomShard},
         {QString::fromLatin1(LifesongViewEvents::Digits), digits}}
    });
}

bool LifesongPuzzle::codeCorrect() const
{
    if (m_solution.size() != 4)
        return false;
    for (int i = 0; i < 4; ++i) {
        if (m_digits.at(i) != m_solution.at(i).digitValue())
            return false;
    }
    return true;
}

void LifesongPuzzle::checkSolved()
{
    if (m_solved)
        return;
    if (m_topShard == kPinkShard && m_bottomShard == kOrangeShard
        && codeCorrect()) {
        m_solved = true;
        emit closeViewRequested();
        if (!m_event.isEmpty())
            emit eventPublished(m_event);
        if (!m_solvedText.isEmpty())
            emit noticeRequested(m_solvedText);
    }
}

PuzzleView *LifesongPuzzle::createView(QWidget *parent)
{
    auto *view = new LifesongView(parent);

    auto sendFeedback = [view](const QString &text) {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(LifesongViewEvents::Feedback),
            {{QString::fromLatin1(LifesongViewEvents::Text), text},
             {QString::fromLatin1(LifesongViewEvents::DurationMs), 1200}}
        });
    };

    connect(view, &PuzzleView::viewEvent, this,
            [this, view, sendFeedback](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(LifesongViewEvents::Place)) {
            if (m_solved)
                return;
            const int slot = event.payload.value(
                QString::fromLatin1(LifesongViewEvents::Slot)).toInt();
            const QString id = event.payload.value(
                QString::fromLatin1(LifesongViewEvents::ItemId)).toString();
            if (id != kPinkShard && id != kOrangeShard) {
                sendFeedback(QStringLiteral("这块碎片放不进去。"));
                return;
            }
            if (slot == 0) {
                if (!m_topShard.isEmpty()) {
                    sendFeedback(QStringLiteral("上面的槽已经有碎片了。"));
                    return;
                }
                if (m_bottomShard == id) {
                    sendFeedback(QStringLiteral("同一块碎片不能用两次。"));
                    return;
                }
                m_topShard = id;
            } else if (slot == 1) {
                if (!m_bottomShard.isEmpty()) {
                    sendFeedback(QStringLiteral("下面的槽已经有碎片了。"));
                    return;
                }
                if (m_topShard == id) {
                    sendFeedback(QStringLiteral("同一块碎片不能用两次。"));
                    return;
                }
                m_bottomShard = id;
            } else {
                return;
            }
            emit itemConsumed(id);
            sendState(view);
            checkSolved();
            return;
        }

        if (event.type == QLatin1String(LifesongViewEvents::Take)) {
            const int slot = event.payload.value(
                QString::fromLatin1(LifesongViewEvents::Slot)).toInt();
            QString id;
            if (slot == 0 && !m_topShard.isEmpty()) {
                id = m_topShard;
                m_topShard.clear();
            } else if (slot == 1 && !m_bottomShard.isEmpty()) {
                id = m_bottomShard;
                m_bottomShard.clear();
            }
            if (id.isEmpty())
                return;
            emit itemGranted(id);
            emit noticeRequested(QStringLiteral("取回了“%1”。").arg(shardName(id)));
            sendState(view);
            return;
        }

        if (event.type == QLatin1String(LifesongViewEvents::Increment)) {
            if (m_solved)
                return;
            const int index = event.payload.value(
                QString::fromLatin1(LifesongViewEvents::Index)).toInt();
            if (index < 0 || index >= m_digits.size())
                return;
            m_digits[index] = (m_digits.at(index) + 1) % 10;
            sendState(view);
            checkSolved();
        }
    });

    sendState(view);
    return view;
}

void LifesongPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(LifesongArt::panelImage(m_topShard, m_bottomShard, m_digits));
}

QJsonObject LifesongPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("solved"), m_solved);
    state.insert(QStringLiteral("topShard"), m_topShard);
    state.insert(QStringLiteral("bottomShard"), m_bottomShard);
    if (!m_solution.isEmpty())
        state.insert(QStringLiteral("solution"), m_solution);
    QJsonArray digits;
    for (int digit : m_digits)
        digits.append(digit);
    state.insert(QStringLiteral("digits"), digits);
    return state;
}

bool LifesongPuzzle::restoreState(const QJsonObject &state,
                                  QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    const QString top = state.value(QStringLiteral("topShard")).toString();
    const QString bottom = state.value(QStringLiteral("bottomShard")).toString();
    if ((!top.isEmpty() && top != kPinkShard && top != kOrangeShard)
        || (!bottom.isEmpty() && bottom != kPinkShard
            && bottom != kOrangeShard)) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("生命之歌存档包含未知碎片。");
        return false;
    }

    const QJsonArray digits = state.value(QStringLiteral("digits")).toArray();
    if (digits.size() != 4) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("生命之歌密码位数不是 4。");
        return false;
    }
    QVector<int> restored(4, 0);
    for (int i = 0; i < 4; ++i) {
        const int digit = digits.at(i).toInt(-1);
        if (digit < 0 || digit > 9) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("生命之歌密码包含非法数字。");
            return false;
        }
        restored[i] = digit;
    }

    m_topShard = top;
    m_bottomShard = bottom;
    m_digits = restored;
    m_solved = state.value(QStringLiteral("solved")).toBool(false);
    if (state.contains(QStringLiteral("solution"))) {
        const QJsonValue solution = state.value(QStringLiteral("solution"));
        if (!solution.isString()) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("生命之歌 solution 不是字符串。");
            return false;
        }
        m_solution = solution.toString();
    }
    return true;
}

QImage initialLifesongImage()
{
    return LifesongArt::panelImage(QString(), QString(), QVector<int>(4, 0));
}

Puzzle *createLifesongPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new LifesongPuzzle(def, sprite);
}
