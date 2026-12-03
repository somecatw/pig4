#include "lifesongpuzzle.h"

#include "lifesongart.h"
#include "lifesongview.h"
#include "shardart.h"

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

QImage shardIcon(const QString &id)
{
    if (id == kPinkShard)
        return ShardArt::pinkIcon();
    if (id == kOrangeShard)
        return ShardArt::shardIcon(ShardArt::orangeColor());
    return {};
}

} // namespace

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
    const QString expected = m_def.solution.isEmpty()
        ? QStringLiteral("2041") : m_def.solution;
    if (expected.size() != 4)
        return false;
    for (int i = 0; i < 4; ++i) {
        if (m_digits.at(i) != expected.at(i).digitValue())
            return false;
    }
    return true;
}

void LifesongPuzzle::checkSolved()
{
    if (solved())
        return;
    if (m_topShard == kPinkShard && m_bottomShard == kOrangeShard
        && codeCorrect()) {
        finishPuzzle();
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
            if (solved())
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
            emit itemReturned(id, shardName(id), shardIcon(id));
            sendState(view);
            return;
        }

        if (event.type == QLatin1String(LifesongViewEvents::Increment)) {
            if (solved())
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

Puzzle *createLifesongPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new LifesongPuzzle(def, sprite);
}
