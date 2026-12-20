#include "studypuzzle.h"

#include "dynamiccodes.h"
#include "studyart.h"
#include "studyview.h"

#include <QJsonArray>
#include <QRandomGenerator>

namespace
{
const QString kOrangeShard = QStringLiteral("shard_orange");
const QString kBlueShard = QStringLiteral("shard_blue");
const QString kPinkShard = QStringLiteral("shard_pink");
const QString kCyanShard = QStringLiteral("shard_cyan");

bool isStudyShard(const QString &id)
{
    return id == kOrangeShard || id == kBlueShard
        || id == kPinkShard || id == kCyanShard;
}

QString shardName(const QString &id)
{
    if (id == kOrangeShard)
        return QStringLiteral("橙色碎片");
    if (id == kBlueShard)
        return QStringLiteral("蓝色碎片");
    if (id == kPinkShard)
        return QStringLiteral("粉色碎片");
    if (id == kCyanShard)
        return QStringLiteral("青色碎片");
    return id;
}

QString wordToShardId(const QString &word)
{
    const QString w = word.trimmed().toLower();
    if (w == QLatin1String("fire") || w == QLatin1String("orange"))
        return kOrangeShard;
    if (w == QLatin1String("blue"))
        return kBlueShard;
    if (w == QLatin1String("pink"))
        return kPinkShard;
    if (w == QLatin1String("cyan"))
        return kCyanShard;
    return {};
}

QVector<int> initialDigits()
{
    return {2, 4, 0, 0, 0, 0, 0, 0};
}
} // namespace

StudyPuzzle::StudyPuzzle(const PuzzleDef &def, MeshActor *sprite,
                         QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_slots(StudyArt::SlotCount)
    , m_expectedShards{kOrangeShard, kCyanShard, kPinkShard, kBlueShard}
    , m_digits(initialDigits())
    , m_solution(def.config.value("solution").toString(QStringLiteral("24092118")))
    , m_codeId(def.config.value("codeId").toString(QStringLiteral("study_zn")))
    , m_event(def.config.value("event").toString(
          QStringLiteral("puzzle_6N_study.solved")))
    , m_solvedText(def.config.value("solvedText").toString(
          QStringLiteral("门锁解除。")))
    , m_errorText(def.config.value("errorText").toString())
    , m_prompt(def.config.value("prompt").toString(QStringLiteral("交互")))
{
}

QString StudyPuzzle::promptText(const QString &) const
{
    if (!m_solved)
        return m_prompt;
    for (const QString &id : m_slots)
        if (!id.isEmpty())
            return QStringLiteral("取回碎片");
    return QStringLiteral("查看");
}

QString StudyPuzzle::debugStateText() const
{
    return m_solved ? QStringLiteral("Solved") : QString();
}

QString StudyPuzzle::generateRandomPassword() const
{
    auto *rng = QRandomGenerator::global();
    // 小范围随机 (a, b, c, d)，其中 c 和 d 为偶数：
    //   ZN 密码 = (1.5c, 1.5d, 3a, 3b)，四组均为两位数字。
    const int a = 3 + rng->bounded(7);           // 3..9  -> 3a ∈ [09, 27]
    const int b = 3 + rng->bounded(7);           // 3..9  -> 3b ∈ [09, 27]
    const int c = (4 + rng->bounded(7)) * 2;     // 8..20 偶数 -> 1.5c ∈ [12, 30]
    const int d = (2 + rng->bounded(7)) * 2;     // 4..16 偶数 -> 1.5d ∈ [06, 24]
    return QStringLiteral("%1,%2,%3,%4").arg(a).arg(b).arg(c).arg(d);
}

void StudyPuzzle::applyDynamicPassword(const QString &password)
{
    const QStringList parts = password.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() != 4)
        return;
    bool okA = false, okB = false, okC = false, okD = false;
    const int a = parts[0].toInt(&okA);
    const int b = parts[1].toInt(&okB);
    const int c = parts[2].toInt(&okC);
    const int d = parts[3].toInt(&okD);
    if (!okA || !okB || !okC || !okD)
        return;

    const int n0 = (c * 3) / 2;
    const int n1 = (d * 3) / 2;
    const int n2 = a * 3;
    const int n3 = b * 3;
    auto twoDigits = [](int v) {
        return QString::number(qBound(0, v, 99)).rightJustified(2, QLatin1Char('0'));
    };
    m_solution = twoDigits(n0) + twoDigits(n1) + twoDigits(n2) + twoDigits(n3);
    // 第一个数字（1.5c）由系统算好并固定显示在最左侧绿色位。
    m_digits[0] = (qBound(0, n0, 99) / 10) % 10;
    m_digits[1] = qBound(0, n0, 99) % 10;
    applyWorldAppearance(m_sprite);
}

void StudyPuzzle::applyBillardOrder(const QString &order)
{
    const QStringList parts = order.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() != StudyArt::SlotCount)
        return;
    QStringList mapped;
    for (const QString &word : parts) {
        const QString shard = wordToShardId(word);
        if (shard.isEmpty())
            return;
        mapped.push_back(shard);
    }
    m_expectedShards = mapped;
}

void StudyPuzzle::bindDynamicCodes(const DynamicCodeRegistry *codes)
{
    if (codes == nullptr)
        return;
    auto syncBillard = [this, codes] {
        const QString order = codes->code(QStringLiteral("billard_words"));
        if (!order.isEmpty())
            applyBillardOrder(order);
    };
    syncBillard();
    connect(codes, &DynamicCodeRegistry::codesChanged, this, syncBillard);
}

void StudyPuzzle::sendState(PuzzleView *view)
{
    if (view == nullptr)
        return;
    QVariantList digits;
    for (int d : m_digits)
        digits.push_back(d);
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(StudyViewEvents::SetState),
        {{QString::fromLatin1(StudyViewEvents::Slots), m_slots},
         {QString::fromLatin1(StudyViewEvents::Solved), m_solved},
         {QString::fromLatin1(StudyViewEvents::Digits), digits}}
    });
}

bool StudyPuzzle::shardsCorrect() const
{
    if (m_slots.size() != StudyArt::SlotCount
        || m_expectedShards.size() != StudyArt::SlotCount)
        return false;
    for (int i = 0; i < StudyArt::SlotCount; ++i) {
        if (m_slots.at(i) != m_expectedShards.at(i))
            return false;
    }
    return true;
}

bool StudyPuzzle::digitsCorrect() const
{
    if (m_solution.size() != StudyArt::DigitCount
        || m_digits.size() != StudyArt::DigitCount)
        return false;
    for (int i = 0; i < StudyArt::DigitCount; ++i) {
        if (m_digits.at(i) != m_solution.at(i).digitValue())
            return false;
    }
    return true;
}

PuzzleView *StudyPuzzle::createView(QWidget *parent)
{
    auto *view = new StudyPuzzleView(parent);

    auto sendFeedback = [view](const QString &text) {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(StudyViewEvents::Feedback),
            {{QString::fromLatin1(StudyViewEvents::Text), text},
             {QString::fromLatin1(StudyViewEvents::DurationMs), 1200}}
        });
    };

    connect(view, &PuzzleView::viewEvent, this,
            [this, view, sendFeedback](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(StudyViewEvents::Place)) {
            if (m_solved)
                return;
            const int slot = event.payload.value(
                QString::fromLatin1(StudyViewEvents::Slot)).toInt();
            const QString id = event.payload.value(
                QString::fromLatin1(StudyViewEvents::ItemId)).toString();
            if (slot < 0 || slot >= StudyArt::SlotCount)
                return;
            if (!isStudyShard(id)) {
                sendFeedback(QStringLiteral("这块道具放不进去。"));
                return;
            }
            if (!m_slots.at(slot).isEmpty()) {
                sendFeedback(QStringLiteral("这个凹槽已经有碎片了。"));
                return;
            }
            if (m_slots.contains(id)) {
                sendFeedback(QStringLiteral("同一块碎片不能放两次。"));
                return;
            }
            m_slots[slot] = id;
            emit itemConsumed(id);
            sendState(view);
            return;
        }

        if (event.type == QLatin1String(StudyViewEvents::Take)) {
            // 解锁只固定密码和门锁状态，四色碎片还要带去休息室。
            const int slot = event.payload.value(
                QString::fromLatin1(StudyViewEvents::Slot), -1).toInt();
            if (slot < 0 || slot >= StudyArt::SlotCount)
                return;
            const QString id = m_slots.at(slot);
            if (id.isEmpty())
                return;
            m_slots[slot].clear();
            emit itemGranted(id);
            sendState(view);
            return;
        }

        if (event.type == QLatin1String(StudyViewEvents::Increment)) {
            if (m_solved)
                return;
            const int index = event.payload.value(
                QString::fromLatin1(StudyViewEvents::Index)).toInt();
            // 前两位（绿色）由系统根据 1.5c 算好并固定，不允许玩家修改。
            if (index < 2 || index >= StudyArt::DigitCount)
                return;
            m_digits[index] = (m_digits.at(index) + 1) % 10;
            sendState(view);
            return;
        }

        if (event.type == QLatin1String(StudyViewEvents::Submit)) {
            if (m_solved) {
                sendFeedback(QStringLiteral("门锁已解除。"));
                return;
            }
            if (shardsCorrect() && digitsCorrect()) {
                m_solved = true;
                emit closeViewRequested();
                if (!m_event.isEmpty())
                    emit eventPublished(m_event);
                if (!m_solvedText.isEmpty())
                    emit noticeRequested(m_solvedText);
            } else if (!m_errorText.isEmpty()) {
                sendFeedback(m_errorText);
            }
        }
    });

    sendState(view);
    return view;
}

void StudyPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(StudyArt::panelImage(m_slots, m_digits));
}

QJsonObject StudyPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("solved"), m_solved);
    QJsonArray slotsArr;
    for (const QString &s : m_slots)
        slotsArr.append(s);
    state.insert(QStringLiteral("slots"), slotsArr);
    QJsonArray digitsArr;
    for (int d : m_digits)
        digitsArr.append(d);
    state.insert(QStringLiteral("digits"), digitsArr);
    if (!m_solution.isEmpty())
        state.insert(QStringLiteral("solution"), m_solution);
    return state;
}

bool StudyPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();

    const QJsonArray slotsArr = state.value(QStringLiteral("slots")).toArray();
    if (slotsArr.size() != StudyArt::SlotCount) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("书房密码器槽位数量不是 4。");
        return false;
    }
    QStringList restoredSlots;
    for (int i = 0; i < StudyArt::SlotCount; ++i) {
        const QString s = slotsArr.at(i).toString();
        if (!s.isEmpty() && !isStudyShard(s)) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("书房密码器包含未知碎片。");
            return false;
        }
        restoredSlots.push_back(s);
    }

    const QJsonArray digitsArr = state.value(QStringLiteral("digits")).toArray();
    if (digitsArr.size() != StudyArt::DigitCount) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("书房密码器数字位数不是 8。");
        return false;
    }
    QVector<int> restoredDigits(StudyArt::DigitCount, 0);
    for (int i = 0; i < StudyArt::DigitCount; ++i) {
        const int d = digitsArr.at(i).toInt(-1);
        if (d < 0 || d > 9) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("书房密码器包含非法数字。");
            return false;
        }
        restoredDigits[i] = d;
    }

    m_slots = restoredSlots;
    m_digits = restoredDigits;
    m_solved = state.value(QStringLiteral("solved")).toBool(false);
    if (state.contains(QStringLiteral("solution"))
        && state.value(QStringLiteral("solution")).isString()) {
        m_solution = state.value(QStringLiteral("solution")).toString();
    }
    return true;
}

QImage initialStudyImage()
{
    return StudyArt::panelImage(QStringList(StudyArt::SlotCount), initialDigits());
}

Puzzle *createStudyPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new StudyPuzzle(def, sprite);
}
