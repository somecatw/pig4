#include "savecontroller.h"

#include "door.h"
#include "mainwindow.h"
#include "overlayui.h"
#include "playercontroller.h"
#include "puzzle.h"
#include "roommanager.h"
#include "savegame.h"

#include <QBuffer>
#include <QHash>
#include <QJsonArray>
#include <QJsonValue>

namespace
{
QJsonArray vec3Json(const Vec3 &v)
{
    QJsonArray array;
    array.append(double(v.x));
    array.append(double(v.y));
    array.append(double(v.z));
    return array;
}

bool vec3FromJson(const QJsonValue &value, Vec3 *out)
{
    if (out == nullptr || !value.isArray())
        return false;
    const QJsonArray array = value.toArray();
    if (array.size() != 3)
        return false;
    for (const QJsonValue &part : array) {
        if (!part.isDouble())
            return false;
    }
    *out = {float(array.at(0).toDouble()),
            float(array.at(1).toDouble()),
            float(array.at(2).toDouble())};
    return true;
}

QString puzzleKey(const QString &room, const QString &marker)
{
    return room + QLatin1Char('\n') + marker;
}
} // namespace

SaveController::SaveController(MainWindow &window)
    : m_window(window)
{
}

QJsonObject SaveController::capture() const
{
    QJsonObject root = captureState();
    root.insert(QStringLiteral("format"), QStringLiteral("pig4-save"));
    root.insert(QStringLiteral("version"), SaveGame::FormatVersion);
    return root;
}

QJsonObject SaveController::captureState() const
{
    QJsonObject root;
    root.insert(QStringLiteral("world"), m_window.worldState.saveState());

    QJsonObject player;
    if (m_window.camera != nullptr) {
        const Vec3 pos = m_window.camera->camInfo.pos;
        const Vec3 look = pos + m_window.camera->camInfo.frame.axisZ * 400.0f;
        player.insert(QStringLiteral("position"), vec3Json(pos));
        player.insert(QStringLiteral("look"), vec3Json(look));
    }
    QString roomId = m_window.currentRoom;
    if (m_window.roomManager != nullptr && m_window.camera != nullptr) {
        if (Room *room = m_window.roomManager->roomAt(
                m_window.camera->camInfo.pos)) {
            roomId = room->def.id;
        }
    }
    player.insert(QStringLiteral("room"), roomId);
    player.insert(QStringLiteral("inventoryIndex"), m_window.inventoryIndex);
    player.insert(QStringLiteral("inventoryPage"), m_window.inventoryPage);

    // 背包只序列化 item id；名称/图标由道具库在运行时解析。
    QJsonArray inventoryArray;
    for (const QString &id : m_window.inventory)
        inventoryArray.append(id);
    player.insert(QStringLiteral("inventory"), inventoryArray);
    root.insert(QStringLiteral("player"), player);

    QJsonArray doors;
    if (m_window.roomManager != nullptr) {
        for (const Door *door : m_window.roomManager->doors()) {
            if (door == nullptr)
                continue;
            QJsonObject entry;
            entry.insert(QStringLiteral("room"), door->roomId());
            entry.insert(QStringLiteral("marker"), door->markerId());
            entry.insert(QStringLiteral("state"), int(door->state()));
            entry.insert(QStringLiteral("interactionState"),
                         door->interactionState());
            doors.append(entry);
        }
    }
    root.insert(QStringLiteral("doors"), doors);

    QJsonArray blockers;
    if (m_window.roomManager != nullptr) {
        for (const RoomManager::BlockerState &state :
             m_window.roomManager->blockerStates()) {
            QJsonObject entry;
            entry.insert(QStringLiteral("room"), state.room);
            entry.insert(QStringLiteral("marker"), state.marker);
            entry.insert(QStringLiteral("enabled"), state.enabled);
            blockers.append(entry);
        }
    }

    // 拾取/剧情进度已经以 taken.* / flag.story.* 事实保存，这里只剩 blocker 快照。
    QJsonObject items;
    items.insert(QStringLiteral("blockers"), blockers);
    root.insert(QStringLiteral("items"), items);

    QJsonArray puzzles;
    if (m_window.roomManager != nullptr) {
        for (const Puzzle *puzzle : m_window.roomManager->puzzles()) {
            if (puzzle == nullptr)
                continue;
            QJsonObject entry;
            entry.insert(QStringLiteral("room"), puzzle->roomId());
            entry.insert(QStringLiteral("marker"), puzzle->markerId());
            entry.insert(QStringLiteral("kind"), puzzle->kind());
            entry.insert(QStringLiteral("state"), puzzle->saveState());
            puzzles.append(entry);
        }
    }
    root.insert(QStringLiteral("puzzles"), puzzles);

    if (m_window.roomManager != nullptr) {
        root.insert(QStringLiteral("dynamicCodes"),
                    m_window.roomManager->dynamicCodes().saveState());
    }

    root.insert(QStringLiteral("map"), m_window.mapState.saveState());

    // 相册只存媒体池引用；文件本体在 saves/media/ 共享。
    QJsonArray photos;
    for (const PhotoEntry &photo : m_window.photos) {
        QJsonObject entry;
        entry.insert(QStringLiteral("media"), photo.media);
        entry.insert(QStringLiteral("at"), photo.at);
        entry.insert(QStringLiteral("room"), photo.room);
        entry.insert(QStringLiteral("label"), photo.label);
        photos.append(entry);
    }
    root.insert(QStringLiteral("photos"), photos);

    return root;
}

bool SaveController::apply(const QJsonObject &root, QString *errorMessage)
{
    auto fail = [errorMessage](const QString &message) {
        if (errorMessage != nullptr)
            *errorMessage = message;
        return false;
    };

    if (errorMessage != nullptr)
        errorMessage->clear();
    if (root.value(QStringLiteral("format")).toString()
        != QStringLiteral("pig4-save")) {
        return fail(QStringLiteral("不是 pig4 存档。"));
    }
    if (root.value(QStringLiteral("version")).toInt()
        > SaveGame::FormatVersion) {
        return fail(QStringLiteral("存档版本比当前游戏新。"));
    }
    if (m_window.roomManager == nullptr || m_window.camera == nullptr
        || m_window.stage == nullptr) {
        return fail(QStringLiteral("世界还没有加载完成。"));
    }
    if (m_window.stageOverlay != nullptr
        && m_window.stageOverlay->hasContent()) {
        return fail(QStringLiteral("请先关闭当前界面再读档。"));
    }
    if (m_window.player.inPortalTransition())
        return fail(QStringLiteral("翻窗过场中不能读档。"));

    // 事实先恢复：后续系统恢复期间如果触发 predicate，读到的就是存档状态。
    if (!m_window.worldState.restoreState(
            root.value(QStringLiteral("world")).toObject(), errorMessage)) {
        return false;
    }

    // v1/v2 存档的 story 段并入事实：firedTriggers -> trigger.*，introStarted -> flag。
    // completed 没有读取方，直接丢弃。
    const QJsonObject legacyStory = root.value(QStringLiteral("story")).toObject();
    if (!legacyStory.isEmpty()) {
        for (const QJsonValue &value :
             legacyStory.value(QStringLiteral("firedTriggers")).toArray()) {
            QString key = value.toString();
            key.replace(QChar(10), QLatin1Char('@'));
            if (!key.isEmpty())
                m_window.worldState.setFact(QStringLiteral("trigger.") + key);
        }
        if (legacyStory.value(QStringLiteral("introStarted")).toBool(false))
            m_window.worldState.setFact(QStringLiteral("flag.intro_started"));
    }

    const QJsonObject player = root.value(QStringLiteral("player")).toObject();
    QStringList restoredInventory;
    for (const QJsonValue &value :
         player.value(QStringLiteral("inventory")).toArray()) {
        // v1 存档是 {id,name,icon} 对象；v2 起只存 id 字符串。
        const QString id = value.isString()
            ? value.toString()
            : value.toObject().value(QStringLiteral("id")).toString();
        if (id.isEmpty() || restoredInventory.contains(id))
            continue;
        restoredInventory.append(id);
    }
    m_window.inventory = restoredInventory;
    // v2 存档没有 got.* 事实；当前持有就等价于"获得过"。
    for (const QString &id : restoredInventory)
        m_window.worldState.setFact(QStringLiteral("got.") + id);
    m_window.inventoryIndex =
        player.value(QStringLiteral("inventoryIndex")).toInt(-1);
    m_window.inventoryPage =
        player.value(QStringLiteral("inventoryPage")).toInt(0);

    for (const QJsonValue &value : root.value(QStringLiteral("doors")).toArray()) {
        if (!value.isObject())
            continue;
        const QJsonObject entry = value.toObject();
        Door *door = m_window.roomManager->doorSystem()->findDoor(
            entry.value(QStringLiteral("room")).toString(),
            entry.value(QStringLiteral("marker")).toString());
        if (door == nullptr)
            continue;
        const int state = entry.value(QStringLiteral("state")).toInt(-1);
        const int interactionState =
            entry.value(QStringLiteral("interactionState")).toInt(1);
        if (state < int(DoorState::Locked) || state > int(DoorState::Open))
            return fail(QStringLiteral("存档中的门状态非法。"));
        door->restoreState(DoorState(state), interactionState);
    }

    const QJsonObject items = root.value(QStringLiteral("items")).toObject();

    // v1/v2 的 items 快照并入事实；v3 起拾取/剧情进度只在 world.facts 里。
    for (const QJsonValue &value :
         items.value(QStringLiteral("pickups")).toArray()) {
        if (!value.isObject())
            continue;
        const QJsonObject entry = value.toObject();
        if (!entry.value(QStringLiteral("collected")).toBool(false))
            continue;
        const QString room = entry.value(QStringLiteral("room")).toString();
        const QString marker = entry.value(QStringLiteral("marker")).toString();
        if (!room.isEmpty() && !marker.isEmpty()) {
            m_window.worldState.setFact(QStringLiteral("taken.")
                + room + QLatin1Char('.') + marker);
        }
    }
    for (const QJsonValue &value :
         items.value(QStringLiteral("interactions")).toArray()) {
        if (!value.isObject())
            continue;
        const QJsonObject entry = value.toObject();
        if (!entry.value(QStringLiteral("storyPlayed")).toBool(false))
            continue;
        const QString room = entry.value(QStringLiteral("room")).toString();
        const QString marker = entry.value(QStringLiteral("marker")).toString();
        if (!room.isEmpty() && !marker.isEmpty()) {
            m_window.worldState.setFact(QStringLiteral("flag.story.")
                + room + QLatin1Char('.') + marker);
        }
    }
    m_window.roomManager->applyInteractionFacts(m_window.worldState);
    for (const QJsonValue &value :
         items.value(QStringLiteral("blockers")).toArray()) {
        if (!value.isObject())
            continue;
        const QJsonObject entry = value.toObject();
        m_window.roomManager->setBlockerEnabled(
            entry.value(QStringLiteral("room")).toString(),
            entry.value(QStringLiteral("marker")).toString(),
            entry.value(QStringLiteral("enabled")).toBool(true));
    }

    QHash<QString, QJsonObject> puzzleStates;
    for (const QJsonValue &value :
         root.value(QStringLiteral("puzzles")).toArray()) {
        if (!value.isObject())
            continue;
        const QJsonObject entry = value.toObject();
        puzzleStates.insert(puzzleKey(
            entry.value(QStringLiteral("room")).toString(),
            entry.value(QStringLiteral("marker")).toString()),
            entry.value(QStringLiteral("state")).toObject());
    }
    for (Puzzle *puzzle : m_window.roomManager->puzzles()) {
        if (puzzle == nullptr)
            continue;
        const auto it = puzzleStates.constFind(
            puzzleKey(puzzle->roomId(), puzzle->markerId()));
        if (it == puzzleStates.constEnd())
            continue;
        if (!puzzle->restoreState(it.value(), errorMessage))
            return false;
        puzzle->refreshWorldState();
    }

    if (m_window.roomManager != nullptr
        && root.contains(QStringLiteral("dynamicCodes"))) {
        m_window.roomManager->dynamicCodes().restoreState(
            root.value(QStringLiteral("dynamicCodes")).toObject());
    }

    Vec3 position;
    Vec3 look;
    if (vec3FromJson(player.value(QStringLiteral("position")), &position)
        && vec3FromJson(player.value(QStringLiteral("look")), &look)) {
        m_window.player.applyWorldTransform(
            m_window.stage, m_window.camera,
            lookAtTransform(position, look));
    }

    m_window.currentRoom = player.value(QStringLiteral("room")).toString();
    if (m_window.currentRoom.isEmpty()
        || m_window.roomManager->room(m_window.currentRoom) == nullptr) {
        if (Room *room = m_window.roomManager->roomAt(
                m_window.camera->camInfo.pos)) {
            m_window.currentRoom = room->def.id;
        }
    }
    if (m_window.currentRoom.isEmpty()
        || m_window.roomManager->room(m_window.currentRoom) == nullptr) {
        return fail(QStringLiteral("存档中的房间不存在。"));
    }

    // 旧存档没有 photos 字段时清空相册。
    m_window.photos.clear();
    for (const QJsonValue &value : root.value(QStringLiteral("photos")).toArray()) {
        if (!value.isObject())
            continue;
        const QJsonObject entry = value.toObject();
        PhotoEntry photo;
        photo.media = entry.value(QStringLiteral("media")).toString();
        photo.at = entry.value(QStringLiteral("at")).toString();
        photo.room = entry.value(QStringLiteral("room")).toString();
        photo.label = entry.value(QStringLiteral("label")).toString();
        if (!photo.media.isEmpty())
            m_window.photos.append(photo);
    }

    // 旧存档没有 map 字段时会清空已访问房间；updateRoomUi() 随后会重新
    // 标记读档落点所在的房间。
    m_window.mapState.restoreState(
        root.value(QStringLiteral("map")).toObject());
    for (const QString &roomId : m_window.mapState.visitedRooms())
        m_window.worldState.setFact(QStringLiteral("visited.") + roomId);

    if (m_window.inventory.isEmpty()) {
        m_window.inventoryIndex = -1;
        m_window.inventoryPage = 0;
    } else {
        m_window.inventoryIndex =
            qBound(0, m_window.inventoryIndex, m_window.inventory.size() - 1);
        m_window.inventoryPage =
            m_window.inventoryIndex / GameSidebar::SlotsPerPage;
    }

    m_window.player.stopMotion();
    m_window.activeItemId.clear();
    m_window.setHoveredTarget(-1);
    m_window.roomManager->updateRenderRooms(m_window.currentRoom);
    m_window.roomManager->updateCollisionRooms(m_window.currentRoom);
    m_window.stage->updateFrame();
    m_window.refreshInventoryUi();
    m_window.updateRoomUi();
    m_window.updateInteraction();
    return true;
}

bool SaveController::save(const QString &path, QString *errorMessage)
{
    if (m_window.stageOverlay != nullptr
        && m_window.stageOverlay->hasContent()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("请先关闭当前界面再存档。");
        return false;
    }
    if (m_window.player.inPortalTransition()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("翻窗过场中不能存档。");
        return false;
    }
    return SaveGame::writeFile(path, capture(), errorMessage);
}

bool SaveController::load(const QString &path, QString *errorMessage)
{
    QJsonObject root;
    if (!SaveGame::readFile(path, &root, errorMessage))
        return false;
    return apply(root, errorMessage);
}
