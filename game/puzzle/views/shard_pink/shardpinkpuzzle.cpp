#include "shardpinkpuzzle.h"
#include "shardart.h"
#include "shardpinkview.h"

ShardPinkPuzzle::ShardPinkPuzzle(const PuzzleDef &def, MeshActor *sprite,
                                 QObject *parent)
    : Puzzle(def, sprite, parent)
{
    const QString configuredItem = def.config.value("item").toString();
    if (!configuredItem.isEmpty())
        m_itemId = configuredItem;
    m_filled = def.config.value("filled").toBool(true);
}

PuzzleView *ShardPinkPuzzle::createView(QWidget *parent)
{
    auto *view = new ShardPinkPuzzleView(parent);

    auto sendState = [this, view] {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(ShardPinkViewEvents::SetState),
            {{QString::fromLatin1(ShardPinkViewEvents::Filled), m_filled},
             {QString::fromLatin1(ShardPinkViewEvents::ItemId), m_itemId}}
        });
    };
    auto sendFeedback = [view](const QString &text) {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(ShardPinkViewEvents::Feedback),
            {{QString::fromLatin1(ShardPinkViewEvents::Text), text},
             {QString::fromLatin1(ShardPinkViewEvents::DurationMs), 1200}}
        });
    };

    connect(view, &PuzzleView::viewEvent, this,
            [this, sendFeedback](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(ShardPinkViewEvents::Take)) {
            if (!takeItem())
                sendFeedback(QStringLiteral("凹槽是空的。"));
            return;
        }
        if (event.type == QLatin1String(ShardPinkViewEvents::Drop)) {
            const QString id = event.payload.value(
                QString::fromLatin1(ShardPinkViewEvents::ItemId)).toString();
            if (!insertItem(id))
                sendFeedback(QStringLiteral("放不进去。"));
        }
    });

    connect(this, &ShardPinkPuzzle::stateChanged, view, sendState);
    sendState();
    return view;
}

void ShardPinkPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(ShardArt::pinkPanelImage(m_filled));
}

QJsonObject ShardPinkPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("filled"), m_filled);
    state.insert(QStringLiteral("itemId"), m_itemId);
    return state;
}

bool ShardPinkPuzzle::restoreState(const QJsonObject &state,
                                   QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    m_filled = state.value(QStringLiteral("filled")).toBool(m_filled);
    const QString itemId = state.value(QStringLiteral("itemId")).toString();
    if (!itemId.isEmpty())
        m_itemId = itemId;
    emit stateChanged();
    return true;
}

bool ShardPinkPuzzle::takeItem()
{
    if (!m_filled || m_itemId.isEmpty())
        return false;
    m_filled = false;
    applyWorldAppearance(sprite());
    emit stateChanged();
    emit itemGranted(m_itemId);
    emit noticeRequested(QStringLiteral("取走了粉色碎片。"));
    emit eventPublished(QStringLiteral("shard_pink.removed"));
    return true;
}

bool ShardPinkPuzzle::insertItem(const QString &id)
{
    if (m_filled || id != m_itemId)
        return false;
    m_filled = true;
    applyWorldAppearance(sprite());
    emit stateChanged();
    emit itemConsumed(id);
    emit noticeRequested(QStringLiteral("碎片归位了。"));
    emit eventPublished(QStringLiteral("shard_pink.inserted"));
    return true;
}

QImage initialShardPinkImage(const PuzzleDef &def)
{
    const bool filled = def.config.value("filled").toBool(true);
    return ShardArt::pinkPanelImage(filled);
}

Puzzle *createShardPinkPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new ShardPinkPuzzle(def, sprite);
}
