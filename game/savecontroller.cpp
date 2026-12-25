#include "savecontroller.h"

#include "door.h"
#include "item/items/chestitem.h"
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
#include <QScopedValueRollback>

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
    root.insert(QStringLiteral("runTimeMs"), m_window.runTimeMs());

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

    QScopedValueRollback<bool> restoring(m_window.restoringSave, true);
    m_window.autoSavePending = false;
    m_window.cubeShakeClock.invalidate();
    m_window.updateSceneShake();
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
    // 旧测试配方会把唯一的干电池装进遥控器，读档时拆回原来的两件道具。
    const int remoteIndex = restoredInventory.indexOf("remote_with_battery");
    if (remoteIndex >= 0) {
        restoredInventory[remoteIndex] = "remote";
        restoredInventory.append("battery");
        restoredInventory.removeDuplicates();
    }
    // 旧版两只宝箱共用开箱事件。只补发仍持有箱子、已用掉对应开箱道具且未领过的奖励。
    if (m_window.worldState.hasFact("event.chest.opened")) {
        for (QString &id : restoredInventory) {
            const auto *chest = dynamic_cast<const ChestItem *>(m_window.itemDb.item(id));
            if (chest && m_window.worldState.hasFact("got." + chest->unlockWith())
                && !restoredInventory.contains(chest->unlockWith())
                && !m_window.worldState.hasFact("got." + chest->gives())
                && !restoredInventory.contains(chest->gives())) {
                id = chest->gives();
            }
        }
    }
    m_window.inventory = restoredInventory;
    // v2 存档没有 got.* 事实；当前持有就等价于"获得过"。
    for (const QString &id : restoredInventory)
        m_window.worldState.setFact(QStringLiteral("got.") + id);
    // 旧档纸团已经浸湿时，干纸上的线索无法再次查看。
    if (m_window.worldState.hasFact("got.paper_wet"))
        m_window.worldState.setFact("event.paper.unfolded");
    m_window.inventoryIndex =
        player.value(QStringLiteral("inventoryIndex")).toInt(-1);
    m_window.inventoryPage =
        player.value(QStringLiteral("inventoryPage")).toInt(0);

    bool hasEastWing = false;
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
        if (door->roomId() == QLatin1String("room_5ecorridor"))
            hasEastWing = true;
    }
    if (!hasEastWing) {
        // 五东接入前，黑影已出现的存档不会再触发 pickup.key_3。
        auto *doors = m_window.roomManager->doorSystem();
        if (Door *door = doors->findDoor(QStringLiteral("room_billard"), QStringLiteral("billard_5E"));
            door && door->isLocked() && m_window.worldState.hasFact(QStringLiteral("got.key_3"))) {
            doors->applyAction(door, QStringLiteral("unlock"));
        }
        for (Door *door : {doors->findDoor(QStringLiteral("room_5ecorridor"), QStringLiteral("5e_deathsong")),
                           doors->findDoor(QStringLiteral("room_6ecorridor"), QStringLiteral("4e_406"))}) {
            if (door) {
                door->restoreState(DoorState::Locked, 0);
                doors->syncCollider(door);
            }
        }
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
    // m37、m38 共用一份排列。旧档没有卫生间门，不能继承上一条时间线的开门状态。
    const QString deathSong = puzzleKey("room_5ecorridor", "puzzle_billard_lock");
    if (!puzzleStates.contains(deathSong)) {
        puzzleStates.insert(deathSong, {});
        auto *doors = m_window.roomManager->doorSystem();
        if (Door *door = doors->findDoor("room_deathsong", "death_bath")) {
            door->restoreState(DoorState::Locked, 0);
            doors->syncCollider(door);
        }
    }
    // _7_Ruby 模块 4 还会开死亡之歌和档案室。只给旧档补开锁，不重放剧情。
    if (puzzleStates.value(puzzleKey("room_study", "study_cardscan")).value("solved").toBool()) {
        m_window.worldState.setFact("event.study_cardscan.solved");
        auto *doors = m_window.roomManager->doorSystem();
        for (Door *door : {doors->findDoor("room_5ecorridor", "5e_deathsong"),
                           doors->findDoor("room_deathsong", "death_bath"),
                           doors->findDoor("room_doc", "doc_6E")}) {
            if (door && door->isLocked())
                doors->applyAction(door, "unlock");
        }
    }
    // 二东原本已有门锁，旧档缺少密码器状态，不能沿用上一局的 Access。
    const QString eastPassword = puzzleKey("room_2ecorridor", "puzzle_2E");
    if (!puzzleStates.contains(eastPassword))
        puzzleStates.insert(eastPassword, {});
    // 三北接入前的存档已保存了动力室那扇门，当时还没有麻将机关锁。
    const QString mahjong = puzzleKey(QStringLiteral("room_3ncorridor"), QStringLiteral("majiang"));
    if (!puzzleStates.contains(mahjong)) {
        puzzleStates.insert(mahjong, QJsonObject{});
        DoorSystem *doors = m_window.roomManager->doorSystem();
        if (Door *door = doors->findDoor(QStringLiteral("room_power"), QStringLiteral("power_3n"))) {
            door->restoreState(DoorState::Locked, 0);
            doors->syncCollider(door);
        }
    }
    const QString rack = puzzleKey(QStringLiteral("room_404"), QStringLiteral("shotgun"));
    if (!puzzleStates.contains(rack)) {
        // 旧档的四东门可任意打开，窗户和挂架还不存在。
        puzzleStates.insert(rack, QJsonObject{});
        DoorSystem *doors = m_window.roomManager->doorSystem();
        for (Door *door : {doors->findDoor(QStringLiteral("room_4ecorridor"), QStringLiteral("4e_404")),
                           doors->findDoor(QStringLiteral("room_4ncorridor"), QStringLiteral("4N_402")),
                           doors->findDoor(QStringLiteral("room_402"), QStringLiteral("window_1"))}) {
            if (door) {
                door->restoreState(DoorState::Locked, 0);
                doors->syncCollider(door);
            }
        }
    }
    // 旧档没有 m21，不能继承上一局未激活的电池槽。
    const QString battery = puzzleKey("room_4ecorridor", "puzzle_4e");
    if (!puzzleStates.contains(battery))
        puzzleStates.insert(battery, {});
    // 黑影 A 路线启用前的存档没有电脑数字和三东的两个槽位。
    for (const auto &key : {puzzleKey("room_power", "puzzle_computer"),
                            puzzleKey("room_3ecorridor", "puzzle_3e")}) {
        if (!puzzleStates.contains(key))
            puzzleStates.insert(key, {});
    }
    // 旧档没有六芒星时也要清空上一局的队列和领奖状态。
    const QString hexagram = puzzleKey(QStringLiteral("room_5wcorridor"), QStringLiteral("5W_RLUD"));
    if (!puzzleStates.contains(hexagram))
        puzzleStates.insert(hexagram, {});
    // 旧档已有会议室的门，没有四幅肖像的排列和输入记录。
    const QString portraits = puzzleKey("room_6ncorridor", "puzzle_6N");
    if (!puzzleStates.contains(portraits))
        puzzleStates.insert(portraits, {});
    // 旧档缺少 m34 的汉字分配，不沿用上一局的排列。
    const QString eyeChart = puzzleKey("room_pool", "char_pool");
    if (!puzzleStates.contains(eyeChart))
        puzzleStates.insert(eyeChart, {});
    // 轮数由 WorldState 持有，旧档没有墙面条目也要按读入的轮数重绘。
    const QString loopCount = puzzleKey("room_doc", "loopcount");
    if (!puzzleStates.contains(loopCount))
        puzzleStates.insert(loopCount, {});
    const QString dartboard = puzzleKey("room_billard", "dartboard");
    if (!puzzleStates.contains(dartboard))
        puzzleStates.insert(dartboard, {});
    // 旧档没有九巧板，不能把当前局已嵌入的碎片带回旧档。
    const QString jiuqiao = puzzleKey("room_lounge", "puzzle_shards");
    if (!puzzleStates.contains(jiuqiao))
        puzzleStates.insert(jiuqiao, {});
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
    // 旧档可能缺少五东、五北盖板，恢复完魔方后按最终朝向和激活记录计算。
    m_window.roomManager->syncStairBlockers();

    QJsonObject codes = root.value("dynamicCodes").toObject();
    // 旧版 303 可能生成重号。保留首次出现的数字，依次用未使用的键替换重复项。
    // 同一旧档每次读取得到相同结果，注册表会同时更新月亮积木与密码器。
    QString moon = codes.value("moon_303").toString(
        puzzleStates.value(puzzleKey("room_303", "puzzle_303")).value("solution").toString());
    if (moon.size() == 4) {
        for (int i = 1; i < moon.size(); ++i) {
            if (moon.indexOf(moon.at(i)) == i)
                continue;
            for (QChar digit : QStringLiteral("123456789")) {
                if (!moon.contains(digit)) {
                    moon[i] = digit;
                    break;
                }
            }
        }
        codes.insert("moon_303", moon);
    }
    m_window.roomManager->dynamicCodes().restoreState(codes);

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
    m_window.stage->renderSceneFrame();
    m_window.refreshInventoryUi();
    m_window.updateRoomUi();
    m_window.updateInteraction();
    // 旧档没有累计时间，继续保留未知状态，避免从读档时刻开始虚报成绩。
    m_window.savedRunMs = root.value(QStringLiteral("runTimeMs")).toInteger(-1);
    m_window.runLoaded = true;
    m_window.runClock.start();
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
