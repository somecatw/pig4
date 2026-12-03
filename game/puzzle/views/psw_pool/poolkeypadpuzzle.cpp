#include "poolkeypadpuzzle.h"

#include "poolart.h"
#include "poolkeypadview.h"

PuzzleView *PoolKeypadPuzzle::createKeypadView(QWidget *parent)
{
    auto *view = new PoolKeypadView(parent);
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(PoolKeypadViewEvents::SetState),
        {{QString::fromLatin1(PoolKeypadViewEvents::Unlocked), m_unlocked},
         {QString::fromLatin1(PoolKeypadViewEvents::CardTaken), m_rewardTaken},
         {QString::fromLatin1(PoolKeypadViewEvents::Animate), false}}
    });
    connect(view, &PuzzleView::viewEvent, this,
            [this](const PuzzleViewEvent &event) {
        // view 只报告面板被点了一下，能不能取卡由 puzzle 自己判断。
        if (event.type == QLatin1String(PoolKeypadViewEvents::Click))
            takeReward();
    });
    return view;
}

void PoolKeypadPuzzle::onKeypadSolved(PuzzleView *view)
{
    if (m_unlocked)
        return;
    m_unlocked = true;
    applyWorldAppearance(sprite());

    if (auto *poolView = qobject_cast<PoolKeypadView *>(view)) {
        poolView->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(PoolKeypadViewEvents::SetState),
            {{QString::fromLatin1(PoolKeypadViewEvents::Unlocked), true},
             {QString::fromLatin1(PoolKeypadViewEvents::CardTaken), false},
             {QString::fromLatin1(PoolKeypadViewEvents::Animate), true}}
        });
    } else {
        finishPuzzle();
    }
}

void PoolKeypadPuzzle::takeReward()
{
    if (!m_unlocked || m_rewardTaken)
        return;

    // 奖励道具规则属于 puzzle 逻辑，不写进 building.json；以后四碎片
    // 顺序机关也由各自的 puzzle 类维护物品规则。
    m_rewardTaken = true;
    applyWorldAppearance(sprite());
    finishPuzzle();
    emit rewardItem(QStringLiteral("idcard"));
}

void PoolKeypadPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(m_unlocked ? PoolArt::openImage(!m_rewardTaken)
                               : PoolArt::keypadImage());
}

Puzzle *createPoolKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new PoolKeypadPuzzle(def, sprite);
}
