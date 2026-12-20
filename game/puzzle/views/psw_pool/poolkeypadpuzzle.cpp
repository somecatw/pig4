#include "poolkeypadpuzzle.h"

#include "poolart.h"
#include "poolkeypadview.h"

#include "TV/tvcode.h"
#include "dynamiccodes.h"
#include "worldstate.h"

#include <QDebug>

PoolKeypadPuzzle::PoolKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite,
                                   QObject *parent)
    : KeypadPuzzle(def, sprite, parent)
{
    if (m_solution.isEmpty())
        m_solution = TVCode::Normal;
}

void PoolKeypadPuzzle::sendState(PuzzleView *view, bool animate) const
{
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(PoolKeypadViewEvents::SetState),
        {{QString::fromLatin1(PoolKeypadViewEvents::Unlocked), m_unlocked},
         {QString::fromLatin1(PoolKeypadViewEvents::Hidden), m_hiddenSolved},
         {QString::fromLatin1(PoolKeypadViewEvents::CardTaken), m_rewardTaken},
         {QString::fromLatin1(PoolKeypadViewEvents::Animate), animate}}
    });
}

PuzzleView *PoolKeypadPuzzle::createKeypadView(QWidget *parent)
{
    auto *view = new PoolKeypadView(parent);
    sendState(view, false);
    connect(view, &PuzzleView::viewEvent, this,
            [this](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(PoolKeypadViewEvents::Click))
            takeReward();
    });
    return view;
}

bool PoolKeypadPuzzle::tryUnlock(PuzzleView *view, const QString &input)
{
    if (m_unlocked)
        return true;

    // 原版：电视没打开时，即使密码正确也按错误处理。
    const bool hidden = m_codes && input == m_codes->code(TVCode::HiddenId)
        && TVCode::isHidden(input);
    if ((!hidden && input != m_solution) || !worldState()
        || !worldState()->hasFact(QStringLiteral("event.tv.on")))
        return false;

    qDebug() << "pool keypad: unlocked";
    m_unlocked = true;
    m_hiddenSolved = hidden;
    emit eventPublished(QStringLiteral("puzzle_pool.solved"));
    if (m_hiddenSolved)
        emit eventPublished(QStringLiteral("pool.hidden"));
    applyWorldAppearance(sprite());

    sendState(view, true);
    emit noticeRequested(QStringLiteral("密码正确。"), 1600);
    return true;
}

void PoolKeypadPuzzle::takeReward()
{
    if (!m_unlocked || m_rewardTaken)
        return;

    m_rewardTaken = true;
    m_solved = true;
    applyWorldAppearance(sprite());
    emit closeViewRequested();
    emit itemGranted(QStringLiteral("idcard"));
    emit noticeRequested(QStringLiteral("得到“临时门禁卡”。"));
}

void PoolKeypadPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(m_unlocked ? PoolArt::openImage(!m_rewardTaken, m_hiddenSolved)
                               : PoolArt::keypadImage());
}

QJsonObject PoolKeypadPuzzle::saveState() const
{
    QJsonObject state = KeypadPuzzle::saveState();
    state.insert(QStringLiteral("unlocked"), m_unlocked);
    state.insert(QStringLiteral("hiddenSolved"), m_hiddenSolved);
    state.insert(QStringLiteral("rewardTaken"), m_rewardTaken);
    return state;
}

bool PoolKeypadPuzzle::restoreState(const QJsonObject &state,
                                    QString *errorMessage)
{
    if (!KeypadPuzzle::restoreState(state, errorMessage))
        return false;
    m_unlocked = state.value(QStringLiteral("unlocked")).toBool(false);
    m_hiddenSolved = m_unlocked && state.value(QStringLiteral("hiddenSolved")).toBool();
    m_rewardTaken = state.value(QStringLiteral("rewardTaken")).toBool(false);
    return true;
}

QImage initialPoolKeypadImage()
{
    return PoolArt::keypadImage();
}

Puzzle *createPoolKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new PoolKeypadPuzzle(def, sprite);
}
