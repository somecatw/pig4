#include "storydirector.h"

#include "buildingmanifest.h"
#include "door.h"
#include "doorsystem.h"
#include "overlayui.h"
#include "predicate.h"
#include "room.h"
#include "roommanager.h"
#include "storycatalog.h"
#include "storyui.h"
#include "worldstate.h"

#include <QDebug>
#include <QHash>
#include <QJsonArray>
#include <QtGlobal>

namespace {

QString storyPhaseEvent(const QString &key, const QString &phase)
{
    return QStringLiteral("story.") + key + QLatin1Char('.') + phase;
}

// 更衣室带电水面：eye 高于地板到这个距离时先播一次犹豫，
// 再降到站立高度附近判定触电（站立 eye 高 = EyeHeight 500，世界 Y 向下）。
constexpr float kLockerWarnEyeAboveFloor = 800.0f;
constexpr float kLockerDeathEyeAboveFloor = 540.0f;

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
        connect(m_ctx.storyView, &StoryView::choiceSelected, this,
                [this](int index, const QString &option, const QString &storyKey) {
            qDebug() << "story choice:" << storyKey << index << option;
            if (m_ctx.world != nullptr) {
                m_ctx.world->setFact(
                    QStringLiteral("story.choice.%1.%2").arg(storyKey).arg(index));
            }
        });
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
    const bool introStarted = m_ctx.world != nullptr
        && m_ctx.world->hasFact(QStringLiteral("flag.intro_started"));
    if (introStarted || room != QStringLiteral("room_301")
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

    if (m_ctx.world != nullptr)
        m_ctx.world->setFact(QStringLiteral("flag.intro_started"));
    script.id = QStringLiteral("301_intro");
    script.key = QStringLiteral("301_intro");
    script.title = QStringLiteral("301 / 出生");
    startScript(script);
}

QString StoryDirector::triggerFact(const StoryTriggerDef &trigger) const
{
    const QString key = !trigger.id.isEmpty()
        ? trigger.id
        : trigger.event + QLatin1Char('@') + trigger.story;
    return QStringLiteral("trigger.") + key;
}

bool StoryDirector::tryFireTrigger(const StoryTriggerDef &trigger)
{
    if (triggersSuppressed())
        return false;
    if (m_ctx.stageOverlay == nullptr || m_ctx.stageOverlay->hasContent())
        return false;

    const QString fact = triggerFact(trigger);
    if (trigger.once && m_ctx.world != nullptr && m_ctx.world->hasFact(fact))
        return false;

    const QString room = m_ctx.currentRoom ? m_ctx.currentRoom() : QString();
    if (!trigger.room.isEmpty() && room != trigger.room)
        return false;

    if (!trigger.when.isUndefined() && !trigger.when.isNull()) {
        if (m_ctx.world == nullptr) {
            qWarning() << "story trigger has when but no WorldState:"
                       << trigger.id;
            return false;
        }
        const Predicate::Result when = Predicate::evaluate(trigger.when, *m_ctx.world);
        if (!when.ok) {
            qWarning() << "story trigger predicate error:" << trigger.id
                       << when.detail;
            return false;
        }
        if (!when.value) {
            qDebug() << "story trigger condition unmet:" << trigger.id
                     << when.detail;
            return false;
        }
    }

    if (trigger.once && m_ctx.world != nullptr)
        m_ctx.world->setFact(fact);
    qDebug() << "story trigger:" << trigger.id << trigger.event
             << "->" << trigger.story;
    playRequest(trigger.story);
    return true;
}

void StoryDirector::checkHazards()
{
    if (triggersSuppressed())
        return;
    if (m_ctx.stageOverlay == nullptr || m_ctx.stageOverlay->hasContent())
        return;
    if (m_ctx.gameActive && !m_ctx.gameActive())
        return;
    checkLockerElectricHazard();
    checkFallHazard();
    checkGasHazard();
}

void StoryDirector::checkLockerElectricHazard()
{
    if (m_ctx.roomManager == nullptr || m_ctx.world == nullptr
        || !m_ctx.playerEye) {
        return;
    }
    const QString room = m_ctx.currentRoom ? m_ctx.currentRoom() : QString();
    if (room != QStringLiteral("room_locker"))
        return;
    // 405 的放电机关解开之前，更衣室地面带电。
    if (m_ctx.world->hasFact(QStringLiteral("event.puzzle_electro.solved")))
        return;
    Room *locker = m_ctx.roomManager->room(QStringLiteral("room_locker"));
    if (locker == nullptr)
        return;

    const Vec3 floorWorld = m_ctx.roomManager->roomSourceToWorld(
        locker, Vec3{locker->localCenter.x, locker->localMin.y,
                     locker->localCenter.z});
    const float eyeAboveFloor = floorWorld.y - m_ctx.playerEye().y;

    if (!m_ctx.world->hasFact(QStringLiteral("hazard.locker.warned"))
        && eyeAboveFloor < kLockerWarnEyeAboveFloor) {
        m_ctx.world->setFact(QStringLiteral("hazard.locker.warned"));
        playRequest(QStringLiteral("_0_Dian:module_1"));
        return;
    }
    if (!m_ctx.world->hasFact(QStringLiteral("hazard.locker.dead"))
        && eyeAboveFloor < kLockerDeathEyeAboveFloor) {
        m_ctx.world->setFact(QStringLiteral("hazard.locker.dead"));
        m_ctx.world->setFact(QStringLiteral("ending.electrocution"));
        playRequest(QStringLiteral("_0_Dian:module_2"));
    }
}

// 坠落：将来 4F 北走廊等按房间/条件触发。
void StoryDirector::checkFallHazard()
{
}

// 毒气：将来 402 等按房间/条件触发。
void StoryDirector::checkGasHazard()
{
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
    if (m_cameraOverridden) {
        m_cameraOverridden = false;
        if (m_ctx.resetStoryCamera)
            m_ctx.resetStoryCamera();
    }
    if (m_ctx.hideStoryOverlay)
        m_ctx.hideStoryOverlay(m_ctx.storyView);
    m_ctx.storyView->clearScript();
    m_activeKey.clear();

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
        {QStringLiteral("showPortraits"), &StoryDirector::cmdShowPortraits},
        {QStringLiteral("clearPortraits"), &StoryDirector::cmdClearPortraits},
        {QStringLiteral("showCg"), &StoryDirector::cmdShowCg},
        {QStringLiteral("pic"), &StoryDirector::cmdShowCg},
        {QStringLiteral("clearCg"), &StoryDirector::cmdClearCg},
        {QStringLiteral("setBackground"), &StoryDirector::cmdSetBackground},
        {QStringLiteral("clearBackground"), &StoryDirector::cmdClearBackground},
        {QStringLiteral("setCamera"), &StoryDirector::cmdSetCamera},
        {QStringLiteral("resetCamera"), &StoryDirector::cmdResetCamera},
        {QStringLiteral("showCast"), &StoryDirector::cmdShowCast},
        {QStringLiteral("returnToTitle"), &StoryDirector::cmdReturnToTitle},
        {QStringLiteral("clearItems"), &StoryDirector::cmdClearItems},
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

    m_cameraOverridden = false;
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
    const QString name = m_ctx.itemName ? m_ctx.itemName(itemId) : itemId;
    if (m_ctx.grantItem)
        m_ctx.grantItem(itemId);

    const QString notice = QStringLiteral("获得 ") + name;
    if (m_ctx.stageOverlay != nullptr && m_ctx.stageOverlay->hasContent())
        m_pendingNotices.append(notice);
    else if (m_ctx.showNotice)
        m_ctx.showNotice(notice, 2200);

    qDebug() << "story give item:" << itemId << name << "story" << storyKey;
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

void StoryDirector::cmdShowPortraits(const StoryCommand &command,
                                     const QString &)
{
    if (m_ctx.storyView == nullptr)
        return;

    QList<StoryPortraitSpec> specs;
    for (const QJsonValue &entry : command.args) {
        StoryPortraitSpec spec;
        if (entry.isString()) {
            const QString key = entry.toString().trimmed();
            if (key.isEmpty())
                continue;
            spec.imageKey = key;
            const int sep = key.indexOf(QLatin1Char('_'));
            spec.speaker = sep > 0 ? key.left(sep) : key;
        } else if (entry.isArray()) {
            const QJsonArray pair = entry.toArray();
            if (pair.isEmpty())
                continue;
            spec.speaker = pair.at(0).toString().trimmed();
            spec.imageKey = pair.size() >= 2
                ? pair.at(1).toString().trimmed()
                : spec.speaker;
            if (spec.imageKey.isEmpty())
                continue;
        } else if (entry.isObject()) {
            const QJsonObject obj = entry.toObject();
            spec.speaker = obj.value(QStringLiteral("speaker")).toString().trimmed();
            spec.imageKey = obj.value(QStringLiteral("image")).toString().trimmed();
            if (spec.imageKey.isEmpty())
                spec.imageKey = spec.speaker;
            if (spec.imageKey.isEmpty())
                continue;
            if (spec.speaker.isEmpty()) {
                const int sep = spec.imageKey.indexOf(QLatin1Char('_'));
                spec.speaker = sep > 0 ? spec.imageKey.left(sep) : spec.imageKey;
            }
        } else {
            continue;
        }
        specs.append(spec);
    }

    m_ctx.storyView->setPortraits(specs);
}

void StoryDirector::cmdClearPortraits(const StoryCommand &, const QString &)
{
    if (m_ctx.storyView != nullptr)
        m_ctx.storyView->clearPortraits(false);
}

void StoryDirector::cmdShowCg(const StoryCommand &command,
                              const QString &storyKey)
{
    if (m_ctx.storyView == nullptr)
        return;
    if (command.args.isEmpty() || !command.args.first().isString()) {
        qWarning() << "story showCg needs a cg name, story" << storyKey;
        return;
    }
    const QString name = command.args.at(0).toString().trimmed();
    const QString transition = command.args.size() >= 2
        ? command.args.at(1).toString().trimmed() : QString();
    m_ctx.storyView->showCg(name, transition);
}

void StoryDirector::cmdClearCg(const StoryCommand &command, const QString &)
{
    if (m_ctx.storyView == nullptr)
        return;
    const QString transition = !command.args.isEmpty()
        ? command.args.at(0).toString().trimmed() : QString();
    const bool immediate = transition == QStringLiteral("迅速")
        || transition == QStringLiteral("立即")
        || transition == QStringLiteral("immediate");
    m_ctx.storyView->clearCg(immediate);
}

void StoryDirector::cmdSetBackground(const StoryCommand &command,
                                     const QString &storyKey)
{
    if (m_ctx.storyView == nullptr)
        return;
    if (command.args.isEmpty() || !command.args.first().isString()) {
        qWarning() << "story setBackground needs a cg name, story" << storyKey;
        return;
    }
    m_ctx.storyView->setBackground(command.args.first().toString().trimmed());
}

void StoryDirector::cmdClearBackground(const StoryCommand &, const QString &)
{
    if (m_ctx.storyView != nullptr)
        m_ctx.storyView->clearBackground();
}

void StoryDirector::cmdSetCamera(const StoryCommand &command,
                                 const QString &storyKey)
{
    const QJsonArray &args = command.args;
    if (args.size() < 6) {
        qWarning() << "story setCamera needs x y z lookX lookY lookZ, got"
                   << args.size() << "args in" << storyKey;
        return;
    }
    for (int i = 0; i < 6; ++i) {
        if (!args.at(i).isDouble()) {
            qWarning() << "story setCamera argument" << i << "is not a number";
            return;
        }
    }

    const Vec3 pos{float(args.at(0).toDouble()),
                   float(args.at(1).toDouble()),
                   float(args.at(2).toDouble())};
    const Vec3 look{float(args.at(3).toDouble()),
                    float(args.at(4).toDouble()),
                    float(args.at(5).toDouble())};
    m_cameraOverridden = true;
    if (m_ctx.setStoryCamera)
        m_ctx.setStoryCamera(pos, look);
}

void StoryDirector::cmdResetCamera(const StoryCommand &, const QString &)
{
    if (!m_cameraOverridden)
        return;
    m_cameraOverridden = false;
    if (m_ctx.resetStoryCamera)
        m_ctx.resetStoryCamera();
}

void StoryDirector::cmdClearItems(const StoryCommand &, const QString &)
{
    if (m_ctx.clearInventory)
        m_ctx.clearInventory();
}

void StoryDirector::cmdReturnToTitle(const StoryCommand &, const QString &)
{
    if (m_ctx.returnToTitle)
        m_ctx.returnToTitle();
}

void StoryDirector::cmdShowCast(const StoryCommand &, const QString &)
{
    if (m_ctx.showCast)
        m_ctx.showCast();
}
