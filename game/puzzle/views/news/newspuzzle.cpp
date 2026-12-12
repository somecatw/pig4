#include "newspuzzle.h"
#include "newsview.h"

#include "worldstate.h"

#include <QRandomGenerator>

NewsPuzzle::NewsPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_event(def.config.value(QStringLiteral("event"))
                  .toString(QStringLiteral("puzzle_5N.solved")))
    , m_prompt(def.config.value(QStringLiteral("prompt"))
                   .toString(QStringLiteral("操作 齿轮")))
{
    m_north = QRandomGenerator::global()->bounded(News::BoltCount);
    resetPresses();
}

QString NewsPuzzle::promptText(const QString &) const
{
    return m_prompt;
}

QString NewsPuzzle::debugStateText() const
{
    return m_solved ? QStringLiteral("Solved")
                    : QStringLiteral("N%1").arg(m_north);
}

void NewsPuzzle::resetPresses()
{
    for (int i = 0; i < News::BoltCount; ++i)
        m_pressOrder[i] = 0;
    m_pressCount = 0;
}

QVector<int> NewsPuzzle::pressedList() const
{
    if (!m_solved)
        return {};
    return News::solutionOrder(m_north);
}

void NewsPuzzle::press(int index, NewsView *view)
{
    if (m_solved || index < 0 || index >= News::BoltCount
        || m_pressOrder[index] != 0) {
        return;
    }

    m_pressOrder[index] = ++m_pressCount;

    // 原版比较的是完整 8 位数组：按错一个位置后永远凑不齐，只能重开。
    QVector<int> target(News::BoltCount, 0);
    const QVector<int> order = News::solutionOrder(m_north);
    for (int k = 0; k < order.size(); ++k)
        target[order.at(k)] = k + 1;

    bool matches = true;
    for (int i = 0; i < News::BoltCount; ++i) {
        if (m_pressOrder[i] != target.at(i)) {
            matches = false;
            break;
        }
    }
    if (!matches)
        return;

    m_solved = true;
    if (!m_event.isEmpty())
        emit eventPublished(m_event);
    emit noticeRequested(QStringLiteral("密码正确。"));

    pushState(view);
    if (view != nullptr)
        view->syncAppearance();
}

void NewsPuzzle::pushState(NewsView *view) const
{
    if (view == nullptr)
        return;
    QVariantList pressed;
    for (int index : pressedList())
        pressed.append(index);
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(NewsViewEvents::State),
        {{QString::fromLatin1(NewsViewEvents::NorthIndex), m_north},
         {QString::fromLatin1(NewsViewEvents::Solved), m_solved},
         {QString::fromLatin1(NewsViewEvents::Pressed), pressed}}
    });
}

void NewsPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(News::panelImage(m_north, m_solved, pressedList()));
}

PuzzleView *NewsPuzzle::createView(QWidget *parent)
{
    // 没解开就重开：按压进度清零（N 的位置不变）。
    if (!m_solved)
        resetPresses();

    auto *view = new NewsView(parent);
    pushState(view);

    connect(view, &PuzzleView::viewEvent, this,
            [this, view](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(NewsViewEvents::Press)) {
            press(event.payload.value(
                QString::fromLatin1(NewsViewEvents::Index), -1).toInt(),
                view);
        }
    });
    return view;
}

QJsonObject NewsPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("north"), m_north);
    state.insert(QStringLiteral("solved"), m_solved);
    return state;
}

bool NewsPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();

    m_north = state.value(QStringLiteral("north")).toInt(m_north) % News::BoltCount;
    if (m_north < 0)
        m_north += News::BoltCount;
    m_solved = state.value(QStringLiteral("solved")).toBool(false);
    resetPresses();

    if (m_solved && worldState() != nullptr && !m_event.isEmpty())
        worldState()->setFact(QStringLiteral("event.") + m_event);
    return true;
}
