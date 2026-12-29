#include "gamesession.h"
#include "inventorywidget.h"
#include "photowidget.h"
#include "devhooks.h"
#include "albumview.h"
#include "castview.h"
#include "door.h"
#include "doorsystem.h"
#include "gameobject.h"
#include "item.h"
#include "itemdb.h"
#include "itemui.h"
#include "mainwindow.h"
#include "mathbase.h"
#include "mediapool.h"
#include "password/passwordkeypadview.h"
#include "predicate.h"
#include "saveslot.h"
#include "savetimeline.h"
#include "puzzle.h"
#include "puzzleui.h"
#include "room.h"
#include "roommanager.h"
#include "shard_pink/shardpinkpuzzle.h"
#include "stage3d.h"
#include "storyui.h"
#include "titleview.h"
#include "transform.h"

#include <QColor>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>

#include <cmath>

namespace {

bool parseVec3Env(const char *name, Vec3 &out)
{
    const QString s = qEnvironmentVariable(name);
    if (s.isEmpty()) return false;
    const QStringList parts = s.split(',');
    if (parts.size() != 3) return false;
    bool okX = false, okY = false, okZ = false;
    const float x = parts[0].toFloat(&okX);
    const float y = parts[1].toFloat(&okY);
    const float z = parts[2].toFloat(&okZ);
    if (!okX || !okY || !okZ) return false;
    out = {x, y, z};
    return true;
}

Transform lookAt(const Vec3 &pos, const Vec3 &target)
{
    Vec3 axisZ = (target - pos).normalized();
    Vec3 up = {0, -1, 0}; // 世界 Y 向下
    Vec3 axisX = axisZ.cross(up);
    if (axisX.len() < 1e-5f) axisX = {1, 0, 0};
    axisX.normalize();
    Vec3 axisY = axisZ.cross(axisX).normalized();
    return {pos, Mat3(axisX, axisY, axisZ)};
}

} // namespace

// PIG4_GIVE=<任意道具 id>：道具库是封闭集合，未知 id 直接告警。
void DevHooks::giveItemById(MainWindow &window, const QString &id)
{
    if (!window.itemDb.contains(id)) {
        qWarning() << "PIG4_GIVE unknown item id:" << id;
        return;
    }
    window.inventory->addItem(id);
}

// PIG4_GIVE=all：发放道具库里的全部道具。
void DevHooks::giveAllItems(MainWindow &window)
{
    for (const QString &id : window.itemDb.ids())
        window.inventory->addItem(id);
    window.inventory->select(0);
}

bool DevHooks::loadDebugScene(MainWindow &window)
{
    if (!qEnvironmentVariableIsSet("PIG4_DUST2"))
        return false;

    GameObject *ttfa = window.stage->loadObj("..\\..\\assets\\dust2\\de_dust2.obj", true);
    if (ttfa == nullptr) {
        qWarning() << "PIG4_DUST2 set but de_dust2.obj could not be loaded";
        return false;
    }

    ttfa->forEach([](MeshActor *curr) { curr->setScale(8.0f); });
    ttfa->setParent(window.stage->root);
    window.camera->translate({-2000, -1250, -7500});

    if (GameObject *ak = window.stage->loadObj("..\\..\\assets\\ak.obj")) {
        ak->forEach([](MeshActor *curr) { curr->setScale(0.25f); });
        ak->setParent(window.camera);
        ak->setTransform(Transform::rotateAroundAxis({0, 1, 0}, 1.57)
                         * Transform::rotateAroundAxis({0, 0, 1}, -1.57));
        ak->translate({75, 37.5, 175});
    }

    const Transform rot = Transform::rotateAroundAxis({1, 0, 0}, -1.57)
                        * Transform::translate({0, 0, -400});
    ttfa->setTransform(rot);
    return true;
}

void DevHooks::startup(MainWindow &window)
{
    if (window.dialogueBar != nullptr) {
        const QString dialogueTest = qEnvironmentVariable("PIG4_DIALOGUE_TEST");
        if (dialogueTest == QStringLiteral("rich")) {
            window.dialogueBar->showNotice(
                QStringLiteral("锁住了，需要 <span style=\"color:#38c838\">“8号钥匙”</span>"),
                3000);
        } else if (!dialogueTest.isEmpty()) {
            window.dialogueBar->showLine(
                QStringLiteral("丹"),
                QStringLiteral("太好了，电梯能用，去别的楼层看看吧。"), 0);
        }
    }

    if (window.session->rooms() != nullptr
        && !qEnvironmentVariableIsEmpty("PIG4_DOOR_OPEN")) {
        window.session->rooms()->doorSystem()->forceOpenAll();
    }

    // PIG4_VISIT_ALL=1：把所有房间标成已访问，方便截图/调试完整地图。
    if (window.session->rooms() != nullptr
        && qEnvironmentVariableIsSet("PIG4_VISIT_ALL")) {
        for (Room *room : window.session->rooms()->rooms()) {
            if (room != nullptr)
                window.mapState.markVisited(room->def.id);
        }
    }

    // PIG4_GIVE=all/icons/combine 预设，或任意道具 id。
    const QString giveItem = qEnvironmentVariable("PIG4_GIVE");
    if (window.session->rooms() != nullptr && giveItem == QStringLiteral("combine")) {
        window.inventory->addItem(QStringLiteral("flashlight"));
        window.inventory->addItem(QStringLiteral("battery"));
    } else if (window.session->rooms() != nullptr
               && (giveItem == QStringLiteral("all")
                   || giveItem == QStringLiteral("all_icons"))) {
        giveAllItems(window);
    } else if (window.session->rooms() != nullptr && giveItem == QStringLiteral("icons")) {
        // 图标预览：钥匙 / 月亮 / 8 种碎片，刚好塞满一页背包。
        for (const char *id : {"bronze_key", "gold_key", "key_5", "moon_block",
                               "shard_pink", "shard_orange", "shard_cyan",
                               "shard_blue", "shard_red", "shard_yellow",
                               "shard_purple", "shard_green"}) {
            window.inventory->addItem(QString::fromLatin1(id));
        }
        window.inventory->select(0);
    } else if (window.session->rooms() != nullptr && !giveItem.isEmpty()) {
        giveItemById(window, giveItem);
    }

    // PIG4_ADD_ITEM=<任意道具 id>
    const QString extraItem = qEnvironmentVariable("PIG4_ADD_ITEM");
    if (window.session->rooms() != nullptr && !extraItem.isEmpty())
        giveItemById(window, extraItem);

    // PIG4_SOLVE=puzzle_303.solved
    const QString solveEvent = qEnvironmentVariable("PIG4_SOLVE");
    if (window.session->rooms() != nullptr && !solveEvent.isEmpty())
        window.session->rooms()->events().publish(solveEvent);

    // 调试出生点：PIG4_CAM_POS/TARGET 优先；PIG4_SPAWN 切换 301/303。
    Vec3 camPos, camTarget;
    const bool hasCamPos = parseVec3Env("PIG4_CAM_POS", camPos);
    const bool hasCamTarget = parseVec3Env("PIG4_CAM_TARGET", camTarget);
    if (hasCamPos && hasCamTarget) {
        const Transform t = lookAt(camPos, camTarget);
        window.camera->setTransform(t);
        window.camera->updatePosition(t);
    } else if (qEnvironmentVariable("PIG4_SPAWN", "303") != "303") {
        const Transform t = lookAt({3809.3f, -498.7f, -560.0f},
                                   {1943.2f, -422.3f, 756.0f});
        window.camera->setTransform(t);
        window.camera->updatePosition(t);
    }

    if (qEnvironmentVariableIsSet("PIG4_DEBUG_OVERLAY")) {
        window.debugOverlay->show();
        window.updateDebugOverlay();
    }

    // PIG4_OPEN_ITEM=moon_block 直接打开道具查看界面。
    const QString openItemTest = qEnvironmentVariable("PIG4_OPEN_ITEM");
    if (!openItemTest.isEmpty()) {
        if (!window.itemDb.contains(openItemTest)) {
            qWarning() << "PIG4_OPEN_ITEM unknown item id:" << openItemTest;
        } else {
            if (!window.inventory->contains(openItemTest))
                window.inventory->addItem(openItemTest);
            window.inventory->select(window.inventory->indexOf(openItemTest));
            window.openItemDetail();
        }

        const QString itemDropTest = qEnvironmentVariable("PIG4_ITEM_DROP");
        if (!itemDropTest.isEmpty())
            window.inventory->detail()->handleItemDrop(itemDropTest);

        const QString itemCombineTest = qEnvironmentVariable("PIG4_ITEM_COMBINE");
        if (!itemCombineTest.isEmpty())
            window.inventory->combineItem(itemCombineTest);
    }

    // PIG4_SELECT_ITEM=<id>：把背包选中项切到指定道具（测试宝箱等需要选中钥匙的交互）。
    const QString selectItem = qEnvironmentVariable("PIG4_SELECT_ITEM");
    if (!selectItem.isEmpty() && window.inventory->contains(selectItem)) {
        window.inventory->select(window.inventory->indexOf(selectItem));
    }

    // PIG4_LOAD/PIG4_SAVE：无界面测试存档往返。读档会覆盖出生点和背包。
    const QString loadPath = qEnvironmentVariable("PIG4_LOAD");
    if (!loadPath.isEmpty()) {
        QString error;
        if (!window.loadGame(loadPath, &error))
            qWarning() << "PIG4_LOAD failed:" << error;
    }
    const QString savePath = qEnvironmentVariable("PIG4_SAVE");
    if (!savePath.isEmpty()) {
        QString error;
        if (!window.saveGame(savePath, &error))
            qWarning() << "PIG4_SAVE failed:" << error;
    }

    // PIG4_SAVE_SELFTEST=1：无界面自检存档树数据层（建议配合 PIG4_SAVE_DIR）。
    if (qEnvironmentVariableIsSet("PIG4_SAVE_SELFTEST")) {
        SaveSlotStore store;
        QString selftestError;

        QJsonObject state1;
        state1.insert(QStringLiteral("world"),
                      QJsonObject{{QStringLiteral("facts"), QJsonArray()}});
        state1.insert(QStringLiteral("player"),
                      QJsonObject{{QStringLiteral("room"),
                                   QStringLiteral("room_301")}});
        QImage thumb(320, 180, QImage::Format_RGB32);
        thumb.fill(QColor(20, 60, 40));

        SaveSlotInfo slot;
        const bool created = store.createSlot(
            state1, QStringLiteral("room_301"), QStringLiteral("三楼·301房"),
            12, thumb, &slot, &selftestError);
        qDebug() << "selftest create:" << created << slot.id << store.savesRoot()
                 << selftestError;

        QJsonObject state2;
        state2.insert(QStringLiteral("world"),
                      QJsonObject{{QStringLiteral("facts"),
                                   QJsonArray{QStringLiteral("got.gold_key")}}});
        state2.insert(QStringLiteral("player"),
                      QJsonObject{{QStringLiteral("room"),
                                   QStringLiteral("room_303")}});
        int node2 = -1;
        const bool appended = store.appendNode(
            slot.id, state2, QStringLiteral("manual"),
            QStringLiteral("room_303"), QStringLiteral("三楼·303房"), 70,
            QImage(), &node2, &selftestError);
        qDebug() << "selftest append:" << appended << "node" << node2
                 << selftestError;

        QList<SaveSlotInfo> slotList;
        store.listSlots(&slotList, &selftestError);
        qDebug() << "selftest list:" << slotList.size()
                 << (slotList.isEmpty() ? QString() : slotList.first().id)
                 << "nodes" << (slotList.isEmpty() ? 0 : slotList.first().nodeCount);

        SaveSlotStore::SlotData data;
        const bool loaded = store.loadSlot(slot.id, &data, &selftestError);
        qDebug() << "selftest load:" << loaded << "head" << data.info.head
                 << "nodes" << data.nodes.size() << selftestError;

        QJsonObject nodeState;
        const bool got = store.loadNodeState(slot.id, node2, &nodeState,
                                             &selftestError);
        qDebug() << "selftest node state:" << got
                 << nodeState.value(QStringLiteral("player")).toObject()
                        .value(QStringLiteral("room")).toString()
                 << selftestError;

        const bool headSet = store.setHead(slot.id, 1, &selftestError);
        qDebug() << "selftest setHead:" << headSet << selftestError;

        // 从 root 再存一个节点，制造一条分支（UI 演示用）。
        int branchNode = -1;
        const bool branched = store.appendNode(
            slot.id, state2, QStringLiteral("manual"),
            QStringLiteral("room_305"), QStringLiteral("三楼·305房"), 90,
            QImage(), &branchNode, &selftestError);
        const bool headRestored = store.setHead(slot.id, node2, &selftestError);
        qDebug() << "selftest branch:" << branched << "node" << branchNode
                 << "head restored" << headRestored << selftestError;

        SaveSlotInfo doomed;
        store.createSlot(state1, QStringLiteral("room_301"),
                         QStringLiteral("待删槽位"), 0, QImage(), &doomed,
                         &selftestError);

        // 删节点：1←2←3 中删掉 2，验证 3 改挂到 1 且 head 不动；
        // 再删 head（3），验证 head 回退到 1；根节点必须拒绝。
        int doomedChild = -1;
        int doomedGrand = -1;
        store.appendNode(doomed.id, state1, QStringLiteral("manual"),
                         QStringLiteral("room_303"), QStringLiteral("三楼·303房"),
                         30, QImage(), &doomedChild, &selftestError);
        store.appendNode(doomed.id, state1, QStringLiteral("manual"),
                         QStringLiteral("room_305"), QStringLiteral("三楼·305房"),
                         40, QImage(), &doomedGrand, &selftestError);
        const bool middleDeleted = store.deleteNode(doomed.id, doomedChild,
                                                    &selftestError);
        SaveSlotStore::SlotData afterMiddle;
        int grandParent = -2;
        int headAfterMiddle = -1;
        if (store.loadSlot(doomed.id, &afterMiddle, &selftestError)) {
            headAfterMiddle = afterMiddle.info.head;
            for (const SaveNodeInfo &node : afterMiddle.nodes) {
                if (node.id == doomedGrand)
                    grandParent = node.parent;
            }
        }
        const bool headDeleted = store.deleteNode(doomed.id, doomedGrand,
                                                  &selftestError);
        SaveSlotStore::SlotData afterHead;
        int headAfterDelete = -2;
        if (store.loadSlot(doomed.id, &afterHead, &selftestError))
            headAfterDelete = afterHead.info.head;
        const bool rootRefused = !store.deleteNode(doomed.id, 1, &selftestError);

        qDebug() << "selftest delete node:" << middleDeleted
                 << "reparented" << grandParent << "head" << headAfterMiddle
                 << "head delete" << headDeleted << "head ->" << headAfterDelete
                 << "root refused" << rootRefused;

        const bool slotDeleted = store.deleteSlot(doomed.id, &selftestError);
        qDebug() << "selftest delete slot:" << slotDeleted << doomed.id
                 << selftestError;
    }

    // PIG4_FLAG=flag.a,flag.b：显式注入事实（放在读档之后，方便测试 predicate）。
    const QString flagList = qEnvironmentVariable("PIG4_FLAG");
    if (!flagList.isEmpty()) {
        for (const QString &fact : flagList.split(',', Qt::SkipEmptyParts)) {
            const QString trimmed = fact.trimmed();
            if (!trimmed.isEmpty())
                window.worldState.setFact(trimmed);
        }
    }

    // PIG4_LEAF=item.gold_key,here.room_301：逐个求值事实/resolver 叶子。
    const QString leafList = qEnvironmentVariable("PIG4_LEAF");
    if (!leafList.isEmpty()) {
        for (const QString &leaf : leafList.split(',', Qt::SkipEmptyParts)) {
            bool value = false;
            QString leafError;
            if (window.worldState.evaluateLeaf(leaf.trimmed(), &value, &leafError))
                qDebug() << "world leaf:" << leaf.trimmed() << "=" << value;
            else
                qWarning() << "world leaf error:" << leaf.trimmed() << leafError;
        }
    }

    // PIG4_PRED='{"all":["item.gold_key"]}'：求值结构化条件并打印原因。
    const QString predText = qEnvironmentVariable("PIG4_PRED");
    if (!predText.isEmpty()) {
        QJsonParseError parseError{};
        const QJsonDocument doc = QJsonDocument::fromJson(predText.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            qWarning() << "PIG4_PRED parse error:" << parseError.errorString();
        } else {
            const QJsonValue node = doc.isArray()
                ? QJsonValue(doc.array())
                : doc.isObject() ? QJsonValue(doc.object()) : QJsonValue();
            const Predicate::Result result = Predicate::evaluate(node, window.worldState);
            qDebug() << "world predicate:"
                     << (result.ok ? (result.value ? "true" : "false") : "error")
                     << "detail:" << result.detail;
        }
    }

    // PIG4_TARGET_AVAILABLE=room_id/marker_id：打印交互目标的前置条件结果。
    const QString targetProbe = qEnvironmentVariable("PIG4_TARGET_AVAILABLE");
    if (!targetProbe.isEmpty() && window.session->rooms() != nullptr) {
        const QStringList parts = targetProbe.split('/');
        if (parts.size() == 2) {
            for (const InteractTarget &target :
                 window.session->rooms()->interactables()) {
                if (target.room == nullptr || target.room->def.id != parts.at(0)
                    || target.id != parts.at(1)) {
                    continue;
                }
                qDebug() << "target available:" << targetProbe << "="
                         << window.targetAvailable(target)
                         << "collected" << target.collected
                         << "storyPlayed" << target.storyPlayed;
            }
        }
    }

    // PIG4_OPEN_PUZZLE=puzzle_303 直接触发某个 puzzle。放在 LOAD 之后，
    // 这样调试时可以先读档再打开机关，界面会显示读档后的状态。
    const QString openPuzzleTest = qEnvironmentVariable("PIG4_OPEN_PUZZLE");
    if (!openPuzzleTest.isEmpty() && window.session->rooms() != nullptr) {
        for (InteractTarget &target : window.session->rooms()->interactables()) {
            if (target.id == openPuzzleTest && target.puzzle != nullptr) {
                target.puzzle->debugActivateAt(target.id);
                break;
            }
        }
    }

    if (qEnvironmentVariableIsSet("PIG4_OPEN_MAP"))
        window.openMap();
    if (qEnvironmentVariableIsSet("PIG4_OPEN_OPTIONS"))
        window.openOptionsMenu();

    // PIG4_WORLD_DUMP=1：启动结束时把事实集合打到日志（无界面测试用）。
    if (qEnvironmentVariableIsSet("PIG4_WORLD_DUMP")) {
        for (const QString &fact : window.worldState.sortedFacts())
            qDebug() << "world fact:" << fact;
        qDebug() << "world resolvers:"
                 << window.worldState.resolverPrefixes().join(QStringLiteral(", "));
    }

    // 时间线调试钩子（先读/存，再开界面，顺序有依赖）。
    const QString timelineLoad = qEnvironmentVariable("PIG4_TIMELINE_LOAD");
    if (!timelineLoad.isEmpty()) {
        QTimer::singleShot(0, &window, [&window, timelineLoad] {
            const QStringList parts = timelineLoad.split(QStringLiteral(":"));
            QString error;
            bool ok = false;
            if (parts.size() == 2)
                ok = window.session->loadTimelineNode(parts.at(0), parts.at(1).toInt(),
                                             &error);
            qDebug() << "timeline load:" << ok << error;
        });
    }
    if (qEnvironmentVariableIsSet("PIG4_TIMELINE_SAVE")) {
        // 先拍照/写笔记后存档时，把保存推迟到这些动作之后。
        const int photoCount = qEnvironmentVariableIntValue("PIG4_TAKE_PHOTO");
        const bool notesSeeded = !qEnvironmentVariable("PIG4_NOTES_WRITE").isEmpty();
        const int saveDelay = (photoCount > 0 || notesSeeded)
            ? 700 + photoCount * 450 : 0;
        QTimer::singleShot(saveDelay, &window, [&window] {
            QString error;
            const bool ok = window.session->saveToTimeline(&error);
            qDebug() << "timeline save:" << ok << error
                     << "slot" << window.session->activeSlotId;
        });
    }
    if (qEnvironmentVariableIsSet("PIG4_OPEN_TIMELINE")) {
        QTimer::singleShot(0, &window, [&window] { window.session->openSaveTimeline(); });
    }
    // PIG4_TIMELINE_SELECT=<nodeId>：打开时间线后选中某个节点（高亮连线截图用）。
    const QString timelineSelect = qEnvironmentVariable("PIG4_TIMELINE_SELECT");
    if (!timelineSelect.isEmpty()) {
        QTimer::singleShot(80, &window, [&window, timelineSelect] {
            if (window.session->saveTimelineView != nullptr)
                window.session->saveTimelineView->selectNode(timelineSelect.toInt());
        });
    }

    // PIG4_TAKE_PHOTO=N：错开时间拍 N 张（等第一帧渲染完）。
    const int photoCount = qEnvironmentVariableIntValue("PIG4_TAKE_PHOTO");
    for (int i = 0; i < photoCount; ++i) {
        QTimer::singleShot(300 + i * 450, &window, [&window] {
            window.takePhoto();
        });
    }

    // PIG4_DROP_PHOTO=1：丢掉内存相册最后一张并回收，验证“无引用才删文件”。
    if (qEnvironmentVariableIsSet("PIG4_DROP_PHOTO")) {
        QTimer::singleShot(700 + photoCount * 450 + 500, &window, [&window] {
            const QString media = window.photoWidget->removeLast();
            if (media.isEmpty()) {
                qDebug() << "photo drop: album empty";
                return;
            }
            const QString path = MediaPool::filePath(media);
            qDebug() << "photo drop:" << media
                     << "file exists after sweep" << QFileInfo::exists(path);
        });
    }

    // PIG4_OPEN_ALBUM=1 / PIG4_OPEN_NOTES=1：打开对应 meta 界面（截图用）。
    if (qEnvironmentVariableIsSet("PIG4_OPEN_ALBUM")) {
        QTimer::singleShot(300 + photoCount * 450 + 500, &window, [&window] {
            window.openAlbum();
        });
    }
    // PIG4_ALBUM_BIG=<index>：相册打开后再打开某张的大图（截图用）。
    const QString albumBig = qEnvironmentVariable("PIG4_ALBUM_BIG");
    if (!albumBig.isEmpty()) {
        QTimer::singleShot(300 + photoCount * 450 + 900, &window,
                           [&window, albumBig] {
            if (window.metaOverlay == nullptr)
                return;
            if (auto *album = qobject_cast<AlbumView *>(
                    window.metaOverlay->content())) {
                album->showBig(albumBig.toInt());
            }
        });
    }
    if (qEnvironmentVariableIsSet("PIG4_OPEN_NOTES")) {
        QTimer::singleShot(400, &window, [&window] { window.openNotes(); });
    }

    // PIG4_NOTES_WRITE=<text>：给当前槽位（或 pending）写入笔记，验证搬运/加载。
    const QString notesWrite = qEnvironmentVariable("PIG4_NOTES_WRITE");
    if (!notesWrite.isEmpty()) {
        QTimer::singleShot(150, &window, [&window, notesWrite] {
            const QString path = window.session->activeSlotId.isEmpty()
                ? SaveSlotStore::pendingNotesPath()
                : SaveSlotStore::slotNotesPath(window.session->activeSlotId);
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile file(path);
            if (file.open(QIODevice::WriteOnly | QIODevice::Text))
                file.write(notesWrite.toUtf8());
            qDebug() << "notes seeded:" << path;
        });
    }

    // PIG4_MOVE_PROBE=<ms>：切飞行、按住 W 一段时间，打印水平位移。
    // 用来验证帧率上限不会改变移动速度（不同 fps 设置下距离应当一致）。
    const int moveProbeMs = qEnvironmentVariableIntValue("PIG4_MOVE_PROBE");
    if (moveProbeMs > 0) {
        QTimer::singleShot(400, &window, [&window, moveProbeMs] {
            QKeyEvent zPress(QEvent::KeyPress, Qt::Key_Z, Qt::NoModifier);
            QKeyEvent zRelease(QEvent::KeyRelease, Qt::Key_Z, Qt::NoModifier);
            QCoreApplication::sendEvent(&window, &zPress);
            QCoreApplication::sendEvent(&window, &zRelease);
            QKeyEvent wPress(QEvent::KeyPress, Qt::Key_W, Qt::NoModifier);
            QCoreApplication::sendEvent(&window, &wPress);
            const Vec3 start = window.camera->camInfo.pos;
            QTimer::singleShot(moveProbeMs, &window, [&window, start] {
                QKeyEvent wRelease(QEvent::KeyRelease, Qt::Key_W,
                                   Qt::NoModifier);
                QCoreApplication::sendEvent(&window, &wRelease);
                const Vec3 end = window.camera->camInfo.pos;
                const float dx = end.x - start.x;
                const float dz = end.z - start.z;
                qDebug() << "move probe:" << std::sqrt(dx * dx + dz * dz);
                QCoreApplication::quit();
            });
        });
    }

    // 在标题页直接预览片尾，不开新档或登记结局。
    if (qEnvironmentVariableIsSet("PIG4_OPEN_CAST")) {
        QTimer::singleShot(0, &window, [&window] {
            if (window.rootStack->currentWidget() != window.titleView)
                return;
            window.rootStack->setCurrentWidget(window.castView);
            window.updateMouseCapture();
            window.castView->start();
        });
    }

    // PIG4_OPEN_TITLE_TIMELINE=1：在标题页点开“读取进度”时间线（截图用）。
    if (qEnvironmentVariableIsSet("PIG4_OPEN_TITLE_TIMELINE")) {
        QTimer::singleShot(100, &window, [&window] {
            if (window.titleView == nullptr || !window.titleView->isVisible())
                return;
            const auto buttons = window.titleView->findChildren<QPushButton *>();
            for (QPushButton *btn : buttons) {
                if (btn->text().contains(QStringLiteral("读取进度"))) {
                    btn->click();
                    break;
                }
            }
        });
    }

    // PIG4_ENTER_GAME=1：走统一入口开新游戏（重置世界/出生/开场）。
    if (qEnvironmentVariableIsSet("PIG4_ENTER_GAME")) {
        QTimer::singleShot(0, &window, [&window] {
            window.session->enterGame(GameSession::GameEntry::NewGame);
        });
    }

    // PIG4_STORY=opening 或 _4_KaiChangBai:module_1 启动剧情界面。
    const QString storyTest = qEnvironmentVariable("PIG4_STORY");
    if (!storyTest.isEmpty()) {
        QTimer::singleShot(0, &window, [&window, storyTest] {
            if (window.stageOverlay == nullptr || window.stageOverlay->hasContent())
                return;
            window.playStoryRequest(storyTest);
        });
    }
}

void DevHooks::updateOverlay(MainWindow &window)
{
    // PIG4_PUZZLE_KEY=9132 逐帧模拟点击数字键。
    static const QString puzzleTestKeys = qEnvironmentVariable("PIG4_PUZZLE_KEY");
    static bool puzzleTestKeySent = false;
    auto *puzzleView = qobject_cast<PuzzleView *>(window.stageOverlay->content());
    if (!puzzleTestKeySent && !puzzleTestKeys.isEmpty() && puzzleView != nullptr) {
        puzzleTestKeySent = true;
        for (QChar ch : puzzleTestKeys) {
            if (ch.isDigit())
                puzzleView->activateKey(ch.digitValue());
        }
    }

    // PIG4_PUZZLE_TEXT=retaw 逐键输入字母密码器。
    static const QString puzzleTestText = qEnvironmentVariable("PIG4_PUZZLE_TEXT");
    static bool puzzleTestTextSent = false;
    if (!puzzleTestTextSent && !puzzleTestText.isEmpty()) {
        if (auto *passwordView = qobject_cast<PasswordKeypadView *>(puzzleView)) {
            puzzleTestTextSent = true;
            for (QChar ch : puzzleTestText)
                passwordView->activateKeyLabel(QString(ch));
        }
    }

    // PIG4_PUZZLE_TAKE=1 + PIG4_PUZZLE_DROP=shard_pink
    static const QString shardTakeTest = qEnvironmentVariable("PIG4_PUZZLE_TAKE");
    static const QString shardDropTest = qEnvironmentVariable("PIG4_PUZZLE_DROP");
    static bool shardTestDone = false;
    if (!shardTestDone && (!shardTakeTest.isEmpty() || !shardDropTest.isEmpty())) {
        if (auto *shard = qobject_cast<ShardPinkPuzzle *>(window.activePuzzle)) {
            shardTestDone = true;
            if (!shardTakeTest.isEmpty() && shardTakeTest != QStringLiteral("0"))
                shard->takeItem();
            if (!shardDropTest.isEmpty())
                shard->insertItem(shardDropTest);
        }
    }

    // PIG4_POOL_CARD=1：每帧向当前 puzzle 面板中心发送鼠标点击；未解锁
    // 和滑开动画期间 puzzle 会忽略，解锁后才会取走门禁卡。
    static const bool poolClickTest =
        qEnvironmentVariableIsSet("PIG4_POOL_CARD");
    if (poolClickTest) {
        if (auto *view = qobject_cast<PuzzleView *>(
                window.stageOverlay->content())) {
            QWidget *panel = view->appearanceWidget();
            if (panel != nullptr) {
                const QPointF center(panel->width() / 2.0,
                                     panel->height() / 2.0);
                QMouseEvent click(QEvent::MouseButtonPress, center, center,
                                  Qt::LeftButton, Qt::LeftButton,
                                  Qt::NoModifier);
                QCoreApplication::sendEvent(panel, &click);
            }
        }
    }

    // PIG4_PUZZLE_DROP_AT=itemId,x,y[;itemId,x,y...]：一次性向当前
    // puzzle 外观面板模拟 itemDroppedAt，用来测多槽拖放机关。
    static const QString puzzleDropAt =
        qEnvironmentVariable("PIG4_PUZZLE_DROP_AT");
    static bool puzzleDropsDone = false;
    if (!puzzleDropsDone && !puzzleDropAt.isEmpty()) {
        if (auto *view = qobject_cast<PuzzleView *>(
                window.stageOverlay->content())) {
            QWidget *panel = view->appearanceWidget();
            if (panel != nullptr) {
                for (const QString &spec : puzzleDropAt.split(
                         QLatin1Char(';'), Qt::SkipEmptyParts)) {
                    const QStringList parts = spec.split(QLatin1Char(','));
                    if (parts.size() != 3)
                        continue;
                    bool okX = false;
                    bool okY = false;
                    const qreal x = parts.at(1).toDouble(&okX);
                    const qreal y = parts.at(2).toDouble(&okY);
                    if (!okX || !okY)
                        continue;
                    const bool invoked = QMetaObject::invokeMethod(
                        panel, "itemDroppedAt", Qt::DirectConnection,
                        Q_ARG(QString, parts.at(0)),
                        Q_ARG(QPoint, QPoint(qRound(x), qRound(y))));
                    qDebug() << "puzzle drop at:" << parts.at(0) << x << y
                             << "invoked" << invoked;
                }
                puzzleDropsDone = true;
            }
        }
    }

    // PIG4_PUZZLE_CLICK=x,y[;x,y...]：一次性向当前 puzzle 的外观面板发送
    // 鼠标按下 + 抬起。放在拖放之后，用来点那些需要命中测试的交互
    // （例如月形凹槽暗格里的 5 号钥匙）。
    static const QString puzzleClicks =
        qEnvironmentVariable("PIG4_PUZZLE_CLICK");
    static bool puzzleClicksDone = false;
    if (!puzzleClicksDone && !puzzleClicks.isEmpty()) {
        if (auto *view = qobject_cast<PuzzleView *>(
                window.stageOverlay->content())) {
            QWidget *panel = view->appearanceWidget();
            if (panel != nullptr) {
                for (const QString &spec : puzzleClicks.split(
                         QLatin1Char(';'), Qt::SkipEmptyParts)) {
                    const QStringList parts = spec.split(QLatin1Char(','));
                    if (parts.size() != 2)
                        continue;
                    bool okX = false;
                    bool okY = false;
                    const qreal x = parts.at(0).toDouble(&okX);
                    const qreal y = parts.at(1).toDouble(&okY);
                    if (!okX || !okY)
                        continue;
                    const QPointF pos(x, y);
                    QMouseEvent press(QEvent::MouseButtonPress, pos, pos,
                                      Qt::LeftButton, Qt::LeftButton,
                                      Qt::NoModifier);
                    QCoreApplication::sendEvent(panel, &press);
                    QMouseEvent release(QEvent::MouseButtonRelease, pos, pos,
                                        Qt::LeftButton, Qt::NoButton,
                                        Qt::NoModifier);
                    QCoreApplication::sendEvent(panel, &release);
                }
                puzzleClicksDone = true;
            }
        }
    }

    // PIG4_STORY_ADVANCE=n / PIG4_STORY_FAST_FORWARD=1
    // PIG4_STORY_SKIP is the old name for the same fast-forward test.
    static const int storyAdvanceTest =
        qEnvironmentVariableIntValue("PIG4_STORY_ADVANCE");
    static const bool storyFastForwardTest =
        qEnvironmentVariableIsSet("PIG4_STORY_FAST_FORWARD")
        || qEnvironmentVariableIsSet("PIG4_STORY_SKIP");
    static bool storyTestDone = false;
    if (!storyTestDone && (storyAdvanceTest > 0 || storyFastForwardTest)) {
        if (auto *story = qobject_cast<StoryView *>(window.stageOverlay->content())) {
            storyTestDone = true;
            for (int i = 0; i < storyAdvanceTest; ++i)
                story->advance();
            if (storyFastForwardTest) {
                if (auto *button = story->findChild<QPushButton *>(
                        QStringLiteral("storyFastForward"))) {
                    button->click();
                } else {
                    story->fastForward();
                }
            }
        }
    }

    // PIG4_ITEM_CLICK=N 点击道具内容区 N 次（每帧一次），验证纸团展开/月亮翻面/开箱。
    static const bool itemClickTest =
        qEnvironmentVariableIsSet("PIG4_ITEM_CLICK");
    static const int itemClickCount =
        qMax(1, qEnvironmentVariableIntValue("PIG4_ITEM_CLICK"));
    static int itemClicksDone = 0;
    if (itemClickTest && itemClicksDone < itemClickCount) {
        if (auto *item = qobject_cast<ItemDetailView *>(window.stageOverlay->content())) {
            if (ItemViewContent *content = item->content()) {
                ++itemClicksDone;
                const QPointF point(content->width() * 0.35,
                                    content->height() * 0.5);
                QMouseEvent click(QEvent::MouseButtonPress, point, point,
                                  Qt::LeftButton, Qt::LeftButton,
                                  Qt::NoModifier);
                QCoreApplication::sendEvent(content, &click);
            }
        }
    }
}

void DevHooks::updateGameplay(MainWindow &window)
{
    if (qEnvironmentVariableIsSet("PIG4_LOG_CAMERA")) {
        static int camLogFrame = 0;
        if (camLogFrame++ % 30 == 0)
            qDebug() << "camera" << window.camera->camInfo.pos.to_string().c_str();
    }

    // 检查准星提示的 rich text 渲染。
    static const bool richPromptTest =
        qEnvironmentVariableIsSet("PIG4_RICH_PROMPT_TEST");
    if (richPromptTest) {
        window.stage->interactionPrompt =
            QStringLiteral("锁住了，需要 <span style=\"color:#38c838\">“8号钥匙”</span>");
        window.stage->interactionHover = true;
    }

    // 等准星第一次命中交互目标后，逐帧注入 PIG4_TEST_INPUT 里的按键。
    static const QString testInput = qEnvironmentVariable("PIG4_TEST_INPUT");
    static bool testInputStarted = false;
    static int testInputIndex = 0;
    if (!testInputStarted && window.hoveredTarget >= 0 && !testInput.isEmpty())
        testInputStarted = true;
    if (testInputStarted && testInputIndex < testInput.size()) {
        const QChar ch = testInput.at(testInputIndex++);
        QKeyEvent ev(QEvent::KeyPress, ch.toUpper().unicode(), Qt::NoModifier,
                     QString(ch));
        QCoreApplication::sendEvent(&window, &ev);
    }
}

#ifndef PIG4_DISABLE_CHEATS
void DevHooks::unlockDoorCheat(MainWindow &window)
{
    if (window.session->rooms() == nullptr)
        return;

    DoorSystem *doors = window.session->rooms()->doorSystem();
    QList<InteractTarget> &targets = window.session->rooms()->interactables();
    Door *targetDoor = (window.hoveredTarget >= 0 && window.hoveredTarget < targets.size())
        ? targets[window.hoveredTarget].door : nullptr;

    // 只解锁准星正对着的锁门；没瞄准锁门时什么也不做。
    if (targetDoor == nullptr || !targetDoor->isLocked())
        return;

    targetDoor->unlock();
    doors->syncCollider(targetDoor);
    window.showGameNotice(QStringLiteral("外挂：已解锁 ") + targetDoor->markerId());
    qDebug() << "cheat unlock:" << targetDoor->roomId()
             << targetDoor->markerId();
}
#endif

bool DevHooks::handleKey(MainWindow &window, QKeyEvent *event)
{
    if (window.stageOverlay != nullptr && window.stageOverlay->hasContent())
        return false;

#ifndef PIG4_DISABLE_CHEATS
    if (event->key() == Qt::Key_X) {
        if (!event->isAutoRepeat())
            unlockDoorCheat(window);
        return true;
    }
#endif

    // 开发者测试：T 播开场白；PIG4_STORY=<plot>:<module> 可指定其他段落。
    if (event->key() == Qt::Key_T) {
        if (!event->isAutoRepeat())
            window.playStoryRequest(QStringLiteral("opening"));
        return true;
    }

    return false;
}
