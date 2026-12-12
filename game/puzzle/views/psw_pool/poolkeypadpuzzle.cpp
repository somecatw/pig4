#include "poolkeypadpuzzle.h"

#include "poolart.h"
#include "poolkeypadview.h"

#include "worldstate.h"

#include <QDebug>

PoolKeypadPuzzle::PoolKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite,
                                   QObject *parent)
    : KeypadPuzzle(def, sprite, parent)
{
    if (m_solution.isEmpty())
        m_solution = QStringLiteral("591274638");
    if (!def.config.contains("errorText"))
        m_errorText = QStringLiteral("密码错误。");
    if (!def.config.contains("prompt"))
        m_prompt = QStringLiteral("输入密码");
}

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
        if (event.type == QLatin1String(PoolKeypadViewEvents::Click))
            takeReward();
    });
    return view;
}

void PoolKeypadPuzzle::onKeypadSolved(PuzzleView *view)
{
    if (m_unlocked)
        return;

    // 原版：电视没打开时，即使密码正确也按错误处理。
    if (worldState() == nullptr
        || !worldState()->hasFact(QStringLiteral("event.tv.on"))) {
        qDebug() << "pool keypad: correct code but TV is off";
        showKeypadFeedback(view, keypadErrorText());
        return;
    }

    qDebug() << "pool keypad: unlocked";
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
        m_solved = true;
        emit closeViewRequested();
    }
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
    setWorldTexture(m_unlocked ? PoolArt::openImage(!m_rewardTaken)
                               : PoolArt::keypadImage());
}

QJsonObject PoolKeypadPuzzle::saveState() const
{
    QJsonObject state = KeypadPuzzle::saveState();
    state.insert(QStringLiteral("unlocked"), m_unlocked);
    state.insert(QStringLiteral("rewardTaken"), m_rewardTaken);
    return state;
}

bool PoolKeypadPuzzle::restoreState(const QJsonObject &state,
                                    QString *errorMessage)
{
    if (!KeypadPuzzle::restoreState(state, errorMessage))
        return false;
    m_unlocked = state.value(QStringLiteral("unlocked")).toBool(false);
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
