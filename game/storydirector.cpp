#include "storydirector.h"

#include "buildingmanifest.h"
#include "door.h"
#include "doorsystem.h"
#include "gameui.h"
#include "itemcatalog.h"
#include "overlayui.h"
#include "roommanager.h"
#include "storycatalog.h"
#include "storyui.h"

#include <QDebug>
#include <QHash>
#include <QJsonArray>
#include <QtGlobal>

namespace {

QString storyPhaseEvent(const QString &key, const QString &phase)
{
    return QStringLiteral("story.") + key + QLatin1Char('.') + phase;
}

} // namespace

StoryDirector::StoryDirector(Context ctx, QObject *parent)
    : QObject(parent)
    , m_ctx(std::move(ctx))
{
    if (m_ctx.storyView != nullptr) {
        connect(m_ctx.storyView, &StoryView::commandRequested,
                this, &StoryDirector::handleCommand);
        connect(m_ctx.storyView, &StoryView::storyFinished,
                this, &StoryDirector::closeActiveStory);
    }
}

StoryDirector::~StoryDirector()
{
    delete m_catalog;
    m_catalog = nullptr;
}

bool StoryDirector::loadCatalog(const QString &storyDir)
{
    if (storyDir.isEmpty())
        return false;
    if (m_catalog == nullptr)
        m_catalog = new StoryCatalog();
    return m_catalog->load(storyDir);
}

void StoryDirector::installTriggers()
{
    if (m_ctx.roomManager == nullptr || m_catalog == nullptr)
        return;

    for (const StoryTriggerDef &trigger : m_ctx.roomManager->building().storyTriggers) {
        if (!trigger.room.isEmpty()) {
            qDebug() << "story room trigger:" << trigger.id << trigger.room
                     << "->" << trigger.story;
            continue;
        }
        m_ctx.roomManager->events().on(trigger.event, [this, trigger] {
            tryFireTrigger(trigger);
        });
        qDebug() << "story trigger connection:" << trigger.event
                 << "->" << trigger.story << "once" << trigger.once;
    }
}

void StoryDirector::playRequest(const QString &request)
{
    if (m_catalog == nullptr || !m_catalog->isLoaded()
        || m_ctx.stageOverlay == nullptr) {
        if (m_ctx.showNotice)
            m_ctx.showNotice(QStringLiteral("没有可用的剧情文本。"), 2500);
        return;
    }
    if (m_ctx.stageOverlay->hasContent())
        return;

    const QString trimmed = request.trimmed();
    StoryScript script;
    const bool openingRequest = trimmed.isEmpty()
        || trimmed.compare(QStringLiteral("opening"), Qt::CaseInsensitive) == 0
        || trimmed == QStringLiteral("1");

    if (openingRequest) {
        script = m_catalog->openingScript();
        if (!script.hasLines())
            script = m_catalog->firstScript();
    } else {
        const auto parts = trimmed.split(QLatin1Char(':'), Qt::SkipEmptyParts);
        const QString moduleName = parts.size() > 1 ? parts.value(1) : QString();
        script = m_catalog->script(parts.value(0), moduleName);
    }

    if (!script.hasLines()) {
        if (m_ctx.showNotice)
            m_ctx.showNotice(QStringLiteral("剧情不存在：") + request, 2500);
        return;
    }
    startScript(script);
}

void StoryDirector::startScript(const StoryScript &script)
{
    if (m_ctx.stageOverlay == nullptr || m_ctx.storyView == nullptr
        || !script.hasLines() || m_ctx.stageOverlay->hasContent()) {
        return;
    }

    m_activeKey = script.key.isEmpty() ? script.id : script.key;
    if (m_ctx.roomManager != nullptr) {
        m_ctx.roomManager->events().publish(
            storyPhaseEvent(m_activeKey, QStringLiteral("started")));
    }

    m_ctx.storyView->setScript(script);
    if (m_ctx.showStoryOverlay)
        m_ctx.showStoryOverlay(m_ctx.storyView);
    qDebug() << "story start:" << m_activeKey << script.steps.size()
             << "steps" << script.lineCount() << "lines";
}

bool StoryDirector::triggersSuppressed() const
{
    if (qEnvironmentVariableIsSet("PIG4_SHOW_STORIES"))
        return false;
    return qEnvironmentVariableIsSet("PIG4_SKIP_STORY")
        || qEnvironmentVariableIsSet("PIG4_ROOM_SHOT")
        || qEnvironmentVariableIsSet("PIG4_OPEN_PUZZLE")
        || qEnvironmentVariableIsSet("PIG4_OPEN_ITEM")
        || qEnvironmentVariableIsSet("PIG4_STORY");
}

void StoryDirector::startIntro()
{
    const QString room = m_ctx.currentRoom ? m_ctx.currentRoom() : QString();
    if (m_introStarted || room != QStringLiteral("room_301")
        || qEnvironmentVariableIsSet("PIG4_SKIP_INTRO")
        || triggersSuppressed()) {
        return;
    }
    if (m_catalog == nullptr || m_ctx.stageOverlay == nullptr
        || m_ctx.stageOverlay->hasContent()) {
        return;
    }

    StoryScript script = m_catalog->openingScript();
    const StoryScript roomScript =
        m_catalog->script(QStringLiteral("_7_Ruby"), QStringLiteral("module_1"));
    script.steps += roomScript.steps;
    if (!script.hasLines())
        return;

    m_introStarted = true;
    script.id = QStringLiteral("301_intro");
    script.key = QStringLiteral("301_intro");
    script.title = QStringLiteral("301 / 出生");
    startScript(script);
}

QString StoryDirector::triggerKey(const StoryTriggerDef &trigger) const
{
    if (!trigger.id.isEmpty())
        return trigger.id;
    return trigger.event + QLatin1Char('\n') + trigger.story;
}

bool StoryDirector::tryFireTrigger(const StoryTriggerDef &trigger)
{
    if (triggersSuppressed())
        return false;
    if (m_ctx.stageOverlay == nullptr || m_ctx.stageOverlay->hasContent())
        return false;
    if (trigger.once && m_firedTriggers.contains(triggerKey(trigger)))
        return false;

    const QString room = m_ctx.currentRoom ? m_ctx.currentRoom() : QString();
    if (!trigger.room.isEmpty() && room != trigger.room)
        return false;

    if (!trigger.requiresItems.isEmpty() && m_ctx.inventory) {
        const QList<InventoryItem> &items = m_ctx.inventory();
        for (const QString &required : trigger.requiresItems) {
            bool owned = false;
            for (const InventoryItem &item : items) {
                if (item.id == required) {
                    owned = true;
                    break;
                }
            }
            if (!owned)
                return false;
        }
    }

    if (trigger.once)
        m_firedTriggers.insert(triggerKey(trigger));
    qDebug() << "story trigger:" << trigger.id << trigger.event
             << "->" << trigger.story;
    playRequest(trigger.story);
    return true;
}

void StoryDirector::checkRoomTriggers()
{
    if (triggersSuppressed())
        return;
    if (m_ctx.stageOverlay == nullptr || m_ctx.stageOverlay->hasContent())
        return;
    if (m_ctx.roomManager == nullptr)
        return;

    for (const StoryTriggerDef &trigger : m_ctx.roomManager->building().storyTriggers) {
        if (trigger.room.isEmpty())
            continue;
        if (tryFireTrigger(trigger))
            return;
    }
}

void StoryDirector::closeActiveStory()
{
    if (m_ctx.stageOverlay == nullptr || m_ctx.storyView == nullptr)
        return;
    if (m_ctx.stageOverlay->content() != m_ctx.storyView)
        return;

    const QString finishedKey = m_activeKey;
    if (m_ctx.hideStoryOverlay)
        m_ctx.hideStoryOverlay(m_ctx.storyView);
    m_ctx.storyView->clearScript();
    m_activeKey.clear();
    if (!finishedKey.isEmpty())
        m_completedKeys.insert(finishedKey);

    if (!m_pendingNotices.isEmpty()) {
        if (m_ctx.showNotice)
            m_ctx.showNotice(m_pendingNotices.join(QStringLiteral("   ")), 2200);
        m_pendingNotices.clear();
    }

    if (m_ctx.roomManager != nullptr && !finishedKey.isEmpty()) {
        m_ctx.roomManager->events().publish(
            storyPhaseEvent(finishedKey, QStringLiteral("finished")));
    }
    qDebug() << "story closed:" << finishedKey;

    checkRoomTriggers();
}

QJsonObject StoryDirector::saveState() const
{
    QJsonObject state;
    QStringList fired = m_firedTriggers.values();
    fired.sort();
    QJsonArray firedArray;
    for (const QString &key : fired)
        firedArray.append(key);
    state.insert(QStringLiteral("firedTriggers"), firedArray);

    QStringList completed = m_completedKeys.values();
    completed.sort();
    QJsonArray completedArray;
    for (const QString &key : completed)
        completedArray.append(key);
    state.insert(QStringLiteral("completed"), completedArray);
    state.insert(QStringLiteral("introStarted"), m_introStarted);
    return state;
}

bool StoryDirector::restoreState(const QJsonObject &state,
                                 QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    m_firedTriggers.clear();
    for (const QJsonValue &value :
         state.value(QStringLiteral("firedTriggers")).toArray()) {
        if (value.isString())
            m_firedTriggers.insert(value.toString());
    }
    m_completedKeys.clear();
    for (const QJsonValue &value :
         state.value(QStringLiteral("completed")).toArray()) {
        if (value.isString())
            m_completedKeys.insert(value.toString());
    }
    m_introStarted = state.value(QStringLiteral("introStarted")).toBool(false);
    return true;
}

void StoryDirector::handleCommand(const StoryCommand &command,
                                  const QString &storyKey)
{
    using Handler = void (StoryDirector::*)(const StoryCommand &, const QString &);
    static const QHash<QString, Handler> commands = {
        {QStringLiteral("teleport"), &StoryDirector::cmdTeleport},
        {QStringLiteral("giveItem"), &StoryDirector::cmdGiveItem},
        {QStringLiteral("setDoorState"), &StoryDirector::cmdSetDoorState},
        {QStringLiteral("lockDoor"), &StoryDirector::cmdLockDoor},
        {QStringLiteral("unlockDoor"), &StoryDirector::cmdUnlockDoor},
    };

    const auto it = commands.constFind(command.name);
    if (it == commands.constEnd()) {
        qDebug() << "story command pass:" << command.name
                 << "args" << command.args.size() << "story" << storyKey;
        return;
    }
    (this->*it.value())(command, storyKey);
}

void StoryDirector::cmdTeleport(const StoryCommand &command,
                                const QString &storyKey)
{
    const QJsonArray &args = command.args;
    const bool hasLook = args.size() >= 6;
    if (args.size() != 3 && !hasLook) {
        qWarning() << "story teleport needs x y z [lookX lookY lookZ], got"
                   << args.size() << "args in" << storyKey;
        return;
    }
    for (int i = 0; i < (hasLook ? 6 : 3); ++i) {
        if (!args.at(i).isDouble()) {
            qWarning() << "story teleport argument" << i << "is not a number";
            return;
        }
    }

    const Vec3 pos{float(args.at(0).toDouble()),
                   float(args.at(1).toDouble()),
                   float(args.at(2).toDouble())};
    std::optional<Vec3> look;
    if (hasLook) {
        look = Vec3{float(args.at(3).toDouble()),
                    float(args.at(4).toDouble()),
                    float(args.at(5).toDouble())};
    }

    if (m_ctx.teleportPlayer)
        m_ctx.teleportPlayer(pos, look);
    qDebug() << "story teleport:" << pos.to_string().c_str()
             << "from" << storyKey;
}

void StoryDirector::cmdGiveItem(const StoryCommand &command,
                                const QString &storyKey)
{
    if (command.args.isEmpty() || !command.args.first().isString()) {
        qWarning() << "story giveItem needs an item id, story" << storyKey;
        return;
    }

    const QString itemId = command.args.first().toString();
    const ItemCatalog::Display display = m_ctx.itemCatalog != nullptr
        ? m_ctx.itemCatalog->resolveDisplay(itemId)
        : ItemCatalog::Display{itemId, QImage()};

    if (m_ctx.grantItem)
        m_ctx.grantItem(itemId, display.name, display.icon);

    const QString notice = QStringLiteral("获得 ") + display.name;
    if (m_ctx.stageOverlay != nullptr && m_ctx.stageOverlay->hasContent())
        m_pendingNotices.append(notice);
    else if (m_ctx.showNotice)
        m_ctx.showNotice(notice, 2200);

    qDebug() << "story give item:" << itemId << display.name
             << "story" << storyKey << "icon" << !display.icon.isNull();
}

void StoryDirector::cmdSetDoorState(const StoryCommand &command,
                                    const QString &storyKey)
{
    if (m_ctx.roomManager == nullptr || m_ctx.roomManager->doorSystem() == nullptr)
        return;
    if (command.args.size() < 3
        || !command.args.at(0).isString()
        || !command.args.at(1).isString()
        || !command.args.at(2).isDouble()) {
        qWarning() << "story setDoorState needs room, door and integer state, story"
                   << storyKey;
        return;
    }

    const QString roomId = command.args.at(0).toString();
    const QString doorId = command.args.at(1).toString();
    const int state = command.args.at(2).toInt();
    Door *door = m_ctx.roomManager->doorSystem()->findDoor(roomId, doorId);
    if (door == nullptr) {
        qWarning() << "story setDoorState door not found:" << roomId << doorId;
        return;
    }

    m_ctx.roomManager->doorSystem()->setInteractionState(door, state);
    qDebug() << "story set door state:" << roomId << doorId << state
             << "story" << storyKey;
}

void StoryDirector::cmdLockDoor(const StoryCommand &command,
                                const QString &storyKey)
{
    applyDoorAction(command, storyKey, QStringLiteral("lock"));
}

void StoryDirector::cmdUnlockDoor(const StoryCommand &command,
                                  const QString &storyKey)
{
    applyDoorAction(command, storyKey, QStringLiteral("unlock"));
}

void StoryDirector::applyDoorAction(const StoryCommand &command,
                                    const QString &storyKey,
                                    const QString &action)
{
    if (m_ctx.roomManager == nullptr || m_ctx.roomManager->doorSystem() == nullptr)
        return;
    if (command.args.size() < 2
        || !command.args.at(0).isString()
        || !command.args.at(1).isString()) {
        qWarning() << "story" << action << "needs room and door id, story"
                   << storyKey;
        return;
    }

    const QString roomId = command.args.at(0).toString();
    const QString doorId = command.args.at(1).toString();
    Door *door = m_ctx.roomManager->doorSystem()->findDoor(roomId, doorId);
    if (door == nullptr) {
        qWarning() << "story" << action << "door not found:" << roomId << doorId;
        return;
    }

    m_ctx.roomManager->doorSystem()->applyAction(door, action);
    qDebug() << "story" << action << "door:" << roomId << doorId
             << "story" << storyKey;
}
