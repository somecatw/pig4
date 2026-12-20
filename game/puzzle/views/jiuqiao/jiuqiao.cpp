#include "jiuqiao.h"

#include "puzzleui.h"
#include "worldstate.h"
#include <QJsonArray>
#include <QRandomGenerator>
#include <algorithm>

namespace
{
using namespace Jiuqiao;

const QStringList clues{"3,3,1", "2,3,3", "5,1,1", "2,3,3",
                        "6,1,3", "1,2,1", "6,2,3", "3,2,3"};
const QString defaultOrder = QStringLiteral("01234567");

QStringList hintsFor(const QString &order)
{
    QStringList hints;
    for (QChar index : order)
        hints.append(clues.at(index.digitValue()));
    return hints;
}

bool correct(const QStringList &hints, const QStringList &pieces)
{
    if (pieces.at(Center) != ids.at(Center))
        return false;
    // 橙蓝共享 2,3,3，按线索比较自然允许互换。
    for (int i = 0; i < Center; ++i) {
        const int index = ids.indexOf(pieces.at(i));
        if (index < 0 || index >= Center || clues.at(index) != hints.at(i))
            return false;
    }
    return true;
}

class JiuqiaoPuzzle final : public Puzzle
{
public:
    JiuqiaoPuzzle(const PuzzleDef &def, MeshActor *sprite) : Puzzle(def, sprite) { reset(); }

    QString promptText(const QString &) const override
    {
        return m_solved ? QStringLiteral("查看暗格") : QStringLiteral("九巧板");
    }

    bool holdsItem(const QString &id) const override
    {
        return !id.isEmpty() && m_pieces.contains(id);
    }

    PuzzleView *createView(QWidget *parent) override
    {
        auto *view = Jiuqiao::createView(parent);
        connect(view, &PuzzleView::viewEvent, this, [this, view](const PuzzleViewEvent &event) {
            if (m_solved) {
                if (event.type == "collect" && !m_taken) {
                    m_taken = true;
                    applyWorldAppearance(sprite());
                    emit closeViewRequested();
                    emit itemGranted(QStringLiteral("energy_source"));
                    emit noticeRequested(QStringLiteral("得到“能量源”。"));
                }
                return;
            }

            int slot = event.payload.value("slot", -1).toInt();
            if (slot < 0 || slot > Center)
                return;
            if (event.type == "place") {
                const auto id = event.payload.value("itemId").toString();
                if (!ids.contains(id) || holdsItem(id) || !inInventory(id))
                    return;
                if (id == ids.at(Center))
                    slot = Center;
                else if (slot == Center) {
                    emit noticeRequested(QStringLiteral("一个正方形凹槽。"));
                    return;
                }
                const QString previous = m_pieces.at(slot);
                m_pieces[slot] = id;
                emit itemConsumed(id);
                if (!previous.isEmpty())
                    emit itemGranted(previous);
                m_solved = correct(m_hints, m_pieces);
                sendState(view, m_solved);
                if (m_solved) {
                    emit eventPublished(QStringLiteral("puzzle_shards.solved"));
                    emit noticeRequested(QStringLiteral("答案正确。"), 1500);
                }
            } else if (event.type == "take" && !m_pieces.at(slot).isEmpty()) {
                const auto id = m_pieces.at(slot);
                m_pieces[slot].clear();
                emit itemGranted(id);
                sendState(view);
            }
        });
        sendState(view);
        return view;
    }

    void applyWorldAppearance(MeshActor *) override
    {
        setWorldTexture(panelImage(m_hints, m_pieces, m_solved, m_taken));
    }

    QJsonObject saveState() const override
    {
        return {{"order", m_order}, {"slots", QJsonArray::fromStringList(m_pieces)},
                {"solved", m_solved}, {"rewardTaken", m_taken}};
    }

    bool restoreState(const QJsonObject &state, QString *error) override
    {
        if (state.isEmpty()) {
            reset();
            return true;
        }
        const QString order = state.value("order").toString();
        QString sorted = order;
        std::sort(sorted.begin(), sorted.end());
        const auto raw = state.value("slots").toArray();
        auto invalid = [error] {
            if (error)
                *error = QStringLiteral("九巧板的排列、碎片或领取状态异常。");
            return false;
        };
        if (sorted != defaultOrder || raw.size() != ids.size()
            || !state.value("solved").isBool() || !state.value("rewardTaken").isBool())
            return invalid();

        QStringList pieces;
        for (int i = 0; i < raw.size(); ++i) {
            const QString id = raw.at(i).toString();
            if (!raw.at(i).isString() || (!id.isEmpty()
                && (!ids.contains(id) || pieces.contains(id) || inInventory(id)
                    || (i == Center) != (id == ids.at(Center)))))
                return invalid();
            pieces.append(id);
        }
        const auto hints = hintsFor(order);
        const bool solved = correct(hints, pieces);
        const bool taken = state.value("rewardTaken").toBool();
        if (state.value("solved").toBool() != solved || (taken && !solved))
            return invalid();

        m_order = order;
        m_hints = hints;
        m_pieces = pieces;
        m_solved = solved;
        m_taken = taken;
        return true;
    }

private:
    void reset()
    {
        m_order = defaultOrder;
        std::shuffle(m_order.begin(), m_order.end(), *QRandomGenerator::global());
        m_hints = hintsFor(m_order);
        m_pieces = QStringList(ids.size());
        m_solved = m_taken = false;
    }

    bool inInventory(const QString &id) const
    {
        bool held = false;
        return worldState() && worldState()->evaluateLeaf("item." + id, &held) && held;
    }

    void sendState(PuzzleView *view, bool animate = false) const
    {
        view->applyEvent({"setState", {{"hints", m_hints}, {"slots", m_pieces},
                                      {"solved", m_solved}, {"taken", m_taken},
                                      {"animate", animate}}});
    }

    QString m_order;
    QStringList m_hints, m_pieces;
    bool m_solved = false;
    bool m_taken = false;
};
}

QImage initialJiuqiaoImage()
{
    return Jiuqiao::panelImage(hintsFor(defaultOrder), QStringList(Jiuqiao::ids.size()), false, false);
}

Puzzle *createJiuqiaoPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new JiuqiaoPuzzle(def, sprite);
}
