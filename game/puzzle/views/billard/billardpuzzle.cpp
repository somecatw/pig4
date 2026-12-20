#include "billardpuzzle.h"
#include "billardart.h"
#include "billardview.h"
#include "worldstate.h"

#include <QJsonArray>
#include <QRandomGenerator>

namespace
{
QStringList defaultWords()
{
    return {
        QStringLiteral("fire"),
        QStringLiteral("cyan"),
        QStringLiteral("pink"),
        QStringLiteral("blue"),
    };
}

QStringList shuffledWords()
{
    QStringList words = defaultWords();
    auto *rng = QRandomGenerator::global();
    for (int i = words.size() - 1; i > 0; --i) {
        const int j = rng->bounded(i + 1);
        words.swapItemsAt(i, j);
    }
    return words;
}

bool validWords(const QStringList &words)
{
    return words.size() == BillardArt::GridSize && words.contains("cyan")
        && words.contains("fire") && words.contains("pink") && words.contains("blue");
}

bool correct(const QString &input)
{
    // _9_Color.f_check 比较的是四组连续三字母，组间顺序不限，允许重复点同一格。
    QStringList groups;
    for (int i = 0; i < input.size(); i += 3)
        groups.append(input.mid(i, 3));
    groups.sort();
    return groups == QStringList{"ecb", "ecc", "fcb", "fcc"};
}
} // namespace

BillardPuzzle::BillardPuzzle(const PuzzleDef &def, MeshActor *sprite,
                             QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_words(shuffledWords())
    , m_codeId(def.config.value("codeId").toString(QStringLiteral("billard_words")))
    , m_prompt(def.config.value("prompt").toString(QStringLiteral("交互")))
{
}

QString BillardPuzzle::generateRandomPassword() const
{
    return shuffledWords().join(QLatin1Char(','));
}

void BillardPuzzle::applyDynamicPassword(const QString &password)
{
    const QStringList parts = password.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (!validWords(parts))
        return;
    m_words = parts;
    applyWorldAppearance(m_sprite);
}

BillardPuzzle::Phase BillardPuzzle::phase() const
{
    // 逃脱线刷卡后原作直接打开暗格，放大镜由五西剧情发放。
    if (m_world && (m_world->hasFact("event.study_cardscan.solved")
                    || m_world->hasFact("got.magnifier")))
        return Empty;
    return m_phase;
}

void BillardPuzzle::onRoomEntered(const QString &room)
{
    if (room == roomId() && phase() != m_phase)
        applyWorldAppearance(sprite());
}

void BillardPuzzle::sendState(PuzzleView *view) const
{
    const auto state = phase();
    view->applyEvent({BillardViewEvents::SetState,
                      {{BillardViewEvents::Words, m_words}, {"unlocked", state >= Unlocked},
                       {"open", state >= Open}, {"taken", state == Empty}}});
}

PuzzleView *BillardPuzzle::createView(QWidget *parent)
{
    auto *view = new BillardPuzzleView(parent);
    m_input.clear();
    sendState(view);
    connect(view, &PuzzleView::viewEvent, this, [this, view](const PuzzleViewEvent &event) {
        const auto state = phase();
        if (state == Locked && event.type == BillardViewEvents::Click) {
            const int row = event.payload.value(BillardViewEvents::Row, -1).toInt();
            const int col = event.payload.value(BillardViewEvents::Col, -1).toInt();
            if (row < 0 || row >= BillardArt::GridSize || col < 0 || col >= BillardArt::GridSize)
                return;
            m_input += m_words.at(col).at(row);
            if (m_input.size() < 12)
                return;
            const bool ok = correct(m_input) && m_world && m_world->hasFact("got.blood_paper");
            m_input.clear();
            if (!ok) {
                emit noticeRequested(QStringLiteral("密码错误。"));
                return;
            }
            m_phase = Unlocked;
            sendState(view);
            emit eventPublished("cyan_puzzle.solved");
            emit noticeRequested(QStringLiteral("密码正确。"));
        } else if (state == Unlocked && event.type == BillardViewEvents::Open) {
            m_phase = Open;
            sendState(view);
            applyWorldAppearance(sprite());
            emit eventPublished("cyan_puzzle.opened");
            emit noticeRequested(QStringLiteral("打开了暗格。"));
        } else if (state == Open && event.type == BillardViewEvents::Collect) {
            m_phase = Empty;
            applyWorldAppearance(sprite());
            emit closeViewRequested();
            emit itemGranted("magnifier");
            emit noticeRequested("得到“放大镜”。");
        }
    });
    return view;
}

void BillardPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    const auto state = phase();
    setWorldTexture(BillardArt::panelImage(m_words, state >= Open, state == Empty));
}

QJsonObject BillardPuzzle::saveState() const
{
    QJsonObject state;
    QJsonArray arr;
    for (const QString &w : m_words)
        arr.append(w);
    state.insert(QStringLiteral("words"), arr);
    state.insert("phase", int(m_phase));
    return state;
}

bool BillardPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    // 旧档只保存四列随机词。半途退出的按键序列不跨界面或存档保留。
    const int saved = state.contains("phase") ? state.value("phase").toInt(-1) : Locked;
    const QStringList words = state.value("words").toVariant().toStringList();
    if (saved < Locked || saved > Empty || (state.contains("words") && !validWords(words))) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("娱乐室字母面板的存档无效。");
        return false;
    }
    if (!words.isEmpty())
        m_words = words;
    m_input.clear();
    m_phase = static_cast<Phase>(saved);
    return true;
}

QImage initialBillardImage()
{
    return BillardArt::panelImage(defaultWords());
}

Puzzle *createBillardPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new BillardPuzzle(def, sprite);
}
