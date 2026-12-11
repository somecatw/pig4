#include "devhooks.h"

#include "door.h"
#include "doorsystem.h"
#include "gameobject.h"
#include "item.h"
#include "itemdb.h"
#include "itemui.h"
#include "mainwindow.h"
#include "mathbase.h"
#include "password/passwordkeypadview.h"
#include "puzzle.h"
#include "puzzleui.h"
#include "room.h"
#include "roommanager.h"
#include "shard_pink/shardpinkpuzzle.h"
#include "stage3d.h"
#include "storyui.h"
#include "transform.h"

#include <QColor>
#include <QCoreApplication>
#include <QDebug>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <QTimer>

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
    window.addItem(id);
}

// PIG4_GIVE=all：发放道具库里的全部道具。
void DevHooks::giveAllItems(MainWindow &window)
{
    for (const QString &id : window.itemDb.ids())
        window.addItem(id);
    if (!window.inventory.isEmpty())
        window.inventoryIndex = 0;
    window.refreshInventoryUi();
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

    if (window.roomManager != nullptr
        && !qEnvironmentVariableIsEmpty("PIG4_DOOR_OPEN")) {
        window.roomManager->doorSystem()->forceOpenAll();
    }

    // PIG4_VISIT_ALL=1：把所有房间标成已访问，方便截图/调试完整地图。
    if (window.roomManager != nullptr
        && qEnvironmentVariableIsSet("PIG4_VISIT_ALL")) {
        for (Room *room : window.roomManager->rooms()) {
            if (room != nullptr)
                window.mapState.markVisited(room->def.id);
        }
    }

    // PIG4_GIVE=all/icons/combine 预设，或任意道具 id。
    const QString giveItem = qEnvironmentVariable("PIG4_GIVE");
    if (window.roomManager != nullptr && giveItem == QStringLiteral("combine")) {
        window.addItem(QStringLiteral("remote"));
        window.addItem(QStringLiteral("battery"));
    } else if (window.roomManager != nullptr
               && (giveItem == QStringLiteral("all")
                   || giveItem == QStringLiteral("all_icons"))) {
        giveAllItems(window);
    } else if (window.roomManager != nullptr && giveItem == QStringLiteral("icons")) {
        // 图标预览：钥匙 / 月亮 / 8 种碎片，刚好塞满一页背包。
        for (const char *id : {"bronze_key", "gold_key", "key_5", "moon_block",
                               "shard_pink", "shard_orange", "shard_cyan",
                               "shard_blue", "shard_red", "shard_yellow",
                               "shard_purple", "shard_green"}) {
            window.addItem(QString::fromLatin1(id));
        }
        window.inventoryIndex = 0;
        window.refreshInventoryUi();
    } else if (window.roomManager != nullptr && !giveItem.isEmpty()) {
        giveItemById(window, giveItem);
    }

    // PIG4_ADD_ITEM=<任意道具 id>
    const QString extraItem = qEnvironmentVariable("PIG4_ADD_ITEM");
    if (window.roomManager != nullptr && !extraItem.isEmpty())
        giveItemById(window, extraItem);

    // PIG4_SOLVE=puzzle_303.solved
    const QString solveEvent = qEnvironmentVariable("PIG4_SOLVE");
    if (window.roomManager != nullptr && !solveEvent.isEmpty())
        window.roomManager->events().publish(solveEvent);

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
            if (!window.inventory.contains(openItemTest))
                window.addItem(openItemTest);
            window.inventoryIndex = window.inventory.indexOf(openItemTest);
            window.refreshInventoryUi();
            window.openItemDetail();
        }

        const QString itemDropTest = qEnvironmentVariable("PIG4_ITEM_DROP");
        if (!itemDropTest.isEmpty())
            window.itemDetailView->handleItemDrop(itemDropTest);

        const QString itemCombineTest = qEnvironmentVariable("PIG4_ITEM_COMBINE");
        if (!itemCombineTest.isEmpty())
            window.combineItem(itemCombineTest);
    }

    // PIG4_SELECT_ITEM=<id>：把背包选中项切到指定道具（测试宝箱等需要选中钥匙的交互）。
    const QString selectItem = qEnvironmentVariable("PIG4_SELECT_ITEM");
    if (!selectItem.isEmpty() && window.inventory.contains(selectItem)) {
        window.inventoryIndex = window.inventory.indexOf(selectItem);
        window.refreshInventoryUi();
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

    // PIG4_OPEN_PUZZLE=puzzle_303 直接触发某个 puzzle。放在 LOAD 之后，
    // 这样调试时可以先读档再打开机关，界面会显示读档后的状态。
    const QString openPuzzleTest = qEnvironmentVariable("PIG4_OPEN_PUZZLE");
    if (!openPuzzleTest.isEmpty() && window.roomManager != nullptr) {
        for (InteractTarget &target : window.roomManager->interactables()) {
            if (target.id == openPuzzleTest && target.puzzle != nullptr) {
                target.puzzle->debugActivate();
                break;
            }
        }
    }

    if (qEnvironmentVariableIsSet("PIG4_OPEN_MAP"))
        window.openMap();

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

    // PIG4_ITEM_CLICK=N 点击道具内容区 N 次（每帧一次），验证纸团展开/月亮翻面/宝箱两步。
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

void DevHooks::unlockDoorCheat(MainWindow &window)
{
    if (window.roomManager == nullptr)
        return;

    DoorSystem *doors = window.roomManager->doorSystem();
    QList<InteractTarget> &targets = window.roomManager->interactables();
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

bool DevHooks::handleKey(MainWindow &window, QKeyEvent *event)
{
    if (window.stageOverlay != nullptr && window.stageOverlay->hasContent())
        return false;

    if (event->key() == Qt::Key_X) {
        if (!event->isAutoRepeat())
            unlockDoorCheat(window);
        return true;
    }

    // 开发者测试：T 播开场白；PIG4_STORY=<plot>:<module> 可指定其他段落。
    if (event->key() == Qt::Key_T) {
        if (!event->isAutoRepeat())
            window.playStoryRequest(QStringLiteral("opening"));
        return true;
    }

    return false;
}
