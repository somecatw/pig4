#include "gamesession.h"
#include "mainwindow.h"
#include "dev/devhooks.h"
#include "door.h"
#include "elevatorsystem.h"
#include "inventorywidget.h"
#include "itemicons.h"
#include "photowidget.h"
#include "puzzle.h"
#include "savecontroller.h"
#include "saveslot.h"
#include "storydirector.h"
#include "texturestreamer.h"
#include "titleview.h"
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QStackedWidget>
#include <algorithm>
#include <utility>

QString resolveAssetPath(const QString &rel)
{
#ifdef Q_OS_ANDROID
    const QString resource = QStringLiteral(":/") + rel;
    return QFileInfo::exists(resource) ? resource : QString();
#else
    const QFileInfo direct(rel);
    if (direct.isAbsolute() && direct.exists())
        return direct.absoluteFilePath();

    // macOS bundle 的二进制在 Contents/MacOS，再外面才是 .app 和 build/，
    // 仓库根的 assets/ 要比 Windows 的 exe 多向上两级。
    QStringList bases;
    QDir dir(QCoreApplication::applicationDirPath());
    bases << dir.absolutePath();
    for (int i = 0; i < 6 && dir.cdUp(); ++i)
        bases << dir.absolutePath();
    bases << QDir::currentPath();

    for (const QString &base : bases) {
        const QFileInfo fi(QDir(base).filePath(rel));
        if (fi.exists())
            return fi.absoluteFilePath();
    }
    return {};
#endif
}

namespace {
bool isProgressEvent(const QString &event)
{
    // 危险门前的临时选择没有剧情进度。
    if (event.startsWith("story."))
        return event.endsWith(".finished") && !event.startsWith("story._2_Door:");

    // 除通用解谜事件外，还包括分段密码、解锁后续线索和首次改变楼层布局。
    return event.endsWith(".solved")
        || event == "majiang.unlocked" || event == "majiang.released" || event == "majiang.opened"
        || event == "puzzle_4wmoon.opened"
        || event == "hexagram.board.opened" || event == "hexagram.photo.opened"
        || event == "dartboard.revealed" || event == "tv.on" || event == "cube.turned";
}

// 新游戏出生点：世界坐标（Y 向下）。eye 在 feet 上方 EyeHeight，
// 朝向直接取 F3 叠层里的 forward 向量。
const Vec3 kNewGameFeet{-745.94f, -170.32f, -1057.16f};
const Vec3 kNewGameForward{-0.750f, 0.615f, 0.245f};

Transform newGameSpawnTransform()
{
    const Vec3 eye = kNewGameFeet + Vec3{0.0f, -PlayerController::EyeHeight, 0.0f};
    return lookAtTransform(eye, eye + kNewGameForward * 1000.0f);
}

} // namespace

class SceneLoadingPage final : public QWidget
{
public:
    using QWidget::QWidget;

    void setProgress(int value)
    {
        if (value == progress) return;
        progress = value;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(11, 10, 12));
        const int w = std::min(480, width() * 2 / 3);
        const int x = (width() - w) / 2, y = height() / 2;
        QFont f = font();
        f.setPixelSize(std::clamp(w / 19, 14, 24));
        p.setFont(f);
        p.setPen(QColor(239, 237, 235));
        const QRect label(x, y - 43, w, 36);
        p.drawText(label, Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("正在载入场景"));
        p.drawText(label, Qt::AlignRight | Qt::AlignVCenter, QString::number(progress) + '%');
        p.fillRect(x, y + 6, w, 5, QColor(55, 47, 48));
        p.fillRect(x, y + 6, w * progress / 100, 5, QColor(244, 76, 42));
    }

private:
    int progress = 0;
};

GameSession::GameSession(MainWindow &window)
    : w(window)
{
}

GameSession::~GameSession()
{
    if (w.stage) w.stage->waitForRenderIdle();
    textureStreamer.shutdown();
    // 成员按声明逆序释放，先拆剧情和电梯，再销毁房间及未完成的加载任务。
}

void GameSession::start(bool skipTitle)
{
    loadingPage = new SceneLoadingPage(w.rootStack);
    w.rootStack->addWidget(loadingPage);
    if (skipTitle) {
        startSceneLoad(true);
        if (!sceneReady) return;
        beginNewGame();
        w.rootStack->setCurrentIndex(0);
        QTimer::singleShot(0, this, [this] {
            if (storyDirector != nullptr)
                storyDirector->startIntro();
        });
    } else {
        w.rootStack->setCurrentWidget(w.titleView);
        QTimer::singleShot(0, this, [this] { startSceneLoad(false); });
    }
}

void GameSession::requestGameEntry(GameEntry entry, const QString &slotId, int nodeId)
{
    if (pendingEntry) return;
    if (sceneFailed) {
        failSceneLoad();
        return;
    }
    if (!sceneReady) {
        // 只保留玩家确认的入口。时间线可以先浏览，选定存档后才离开标题页。
        pendingEntry = [this, entry, slotId, nodeId] {
            requestGameEntry(entry, slotId, nodeId);
        };
        w.rootStack->setCurrentWidget(loadingPage);
        return;
    }
    QString error;
    if (!enterGame(entry, slotId, nodeId, &error)) {
        w.rootStack->setCurrentWidget(w.titleView);
        w.titleView->showNotice(error.isEmpty() ? QStringLiteral("读取失败。") : error);
    }
}

void GameSession::failSceneLoad()
{
    sceneFailed = true;
    pendingEntry = {};
    w.rootStack->setCurrentWidget(w.titleView);
    w.titleView->showNotice(QStringLiteral("场景载入失败，请检查游戏资源并重新启动。"));
}

void GameSession::startSceneLoad(bool immediate)
{
    if (!DevHooks::loadDebugScene(w)) {
        const QString iconSample = resolveAssetPath("assets/images/silver_key.png");
        if (!iconSample.isEmpty())
            ItemIcons::setImageDirectory(QFileInfo(iconSample).absolutePath());

        const QString itemsPath = resolveAssetPath("assets/items.json");
        if (!itemsPath.isEmpty()) {
            QString itemError;
            if (!w.itemDb.load(itemsPath, &itemError))
                qWarning() << itemError;
            if (Item *gun = w.itemDb.item("revolver")) {
                gun->setDescriptionProvider([this, loaded = gun->description()] {
                    return w.worldState.hasFact("event.story._5_MeetShadow:module_4.started")
                        ? QStringLiteral("一把左轮手枪，里面没有子弹。") : loaded;
                });
            }
        } else {
            qWarning() << "items.json not found";
        }

        const QString buildingPath = resolveAssetPath("assets/hotel/building.json");
        if (!buildingPath.isEmpty()) {
            roomManager = std::make_unique<RoomManager>(w.stage);
            roomManager->setItemDatabase(&w.itemDb);
            roomManager->setWorldState(&w.worldState);
            roomManager->events().setObserver([this](const QString &event) {
                const QString fact = QStringLiteral("event.") + event;
                if (isProgressEvent(event) && !w.worldState.hasFact(fact))
                    requestAutoSave();
                w.worldState.setFact(fact);
            });
            for (const auto &ending : endingDefinitions()) {
                for (const QString &story : ending.stories) {
                    roomManager->events().on("story." + story + ".finished", [this, ending] {
                        // 仅正常触发的结局写跨档记录，单独预览剧情不解锁。
                        if (!w.worldState.hasFact(ending.requiredFact) || !w.titleView)
                            return;
                        const qint64 ms = runTimeMs();
                        const auto result = EndingResult::calculate(
                            ending.minutes, ms < 0 ? -1 : int(ms / 1000), runLoaded);
                        if (!SaveSlotStore::recordEnding(ending.id, result)) {
                            w.titleView->showNotice(QStringLiteral("结局记录保存失败。"));
                            return;
                        }
                        // 有演职员表时标题页仍在后台，CastView 结束后才会显示。
                        w.titleView->openEndings(ending.id);
                    });
                }
            }
            // 原作在暗线收尾后重新初始化世界。等选择和对白全部结束再重建机关，
            // 沿用本局的时间线、计时和读档记录，不调用 beginNewGame。
            roomManager->events().on("story._17_AnXian:module_7.finished", [this] {
                if (!w.worldState.hasFact("flag.loop.restart"))
                    return;
                resetWorld(true);
                storyDirector->startIntro();
                // resetWorld 清空了本段剧情结束时的待存档请求。
                requestAutoSave();
            });
            w.worldState.registerResolver(QStringLiteral("floors"),
                [this](const QStringList &parts) {
                    return parts.size() == 2
                        && parts.at(1) == QStringLiteral("rotated")
                        && roomManager != nullptr && roomManager->floorsRotated();
                });
            w.worldState.registerResolver(QStringLiteral("placed"),
                [this](const QStringList &parts) {
                    // placed.<item>.<room>.<marker>：直接问机关槽位。
                    if (parts.size() != 4 || roomManager == nullptr)
                        return false;
                    for (Puzzle *puzzle : roomManager->puzzles()) {
                        if (puzzle->roomId() == parts.at(2)
                            && puzzle->markerId() == parts.at(3)) {
                            return puzzle->holdsItem(parts.at(1));
                        }
                    }
                    return false;
                });
            if (!roomManager->beginBuilding(buildingPath, !immediate)) {
                failSceneLoad();
                return;
            }
            advanceSceneLoad(immediate);
            return;
        }
        failSceneLoad();
        return;
    }
    finishSceneLoad();
}

void GameSession::advanceSceneLoad(bool immediate)
{
    QElapsedTimer slice;
    slice.start();
    for (;;) {
        const int progress = roomManager->advanceBuilding();
        if (progress < 0) {
            failSceneLoad();
            return;
        }
        if (progress == 100) {
            loadingPage->setProgress(92);
            if (immediate) finishSceneLoad();
            else QTimer::singleShot(0, this, &GameSession::finishSceneLoad);
            return;
        }
        loadingPage->setProgress(progress);
        if (immediate) continue;
        // 后台解析和碰撞树只需轮询。装配阶段限制每次占用事件循环的时间。
        const bool waiting = progress < 50 || progress >= 76;
        if (waiting || slice.elapsed() >= 6) {
            QTimer::singleShot(waiting ? 16 : 1, this, [this] { advanceSceneLoad(false); });
            return;
        }
    }
}

void GameSession::finishSceneLoad()
{
    if (roomManager != nullptr) {
        {
            // 道具是封闭集合：拾取点和钥匙锁引用了不存在的 id 时直接告警。
            for (const PickupDef &pickup : roomManager->building().pickups) {
                if (!w.itemDb.contains(pickup.item)) {
                    qWarning() << "pickup item missing from items.json:"
                               << pickup.room << pickup.marker << pickup.item;
                }
            }
            for (const LockDef &lock : roomManager->building().locks) {
                if (lock.type == QStringLiteral("key") && !lock.id.isEmpty()
                    && !w.itemDb.contains(lock.id)) {
                    qWarning() << "lock key missing from items.json:"
                               << lock.room << lock.marker << lock.id;
                }
            }

            elevatorSystem = std::make_unique<ElevatorSystem>(roomManager.get(), w.camera, this);
            connect(elevatorSystem.get(), &ElevatorSystem::closePanelRequested,
                    &w, &MainWindow::closePuzzle);
            connect(elevatorSystem.get(), &ElevatorSystem::noticeRequested,
                    &w, &MainWindow::showGameNotice);
            connect(elevatorSystem.get(), &ElevatorSystem::arrivalTeleported, this,
                    [this](const Transform &world, const QString &destRoomId) {
                w.player.applyWorldTransform(w.stage, w.camera, world);
                w.setHoveredTarget(-1);
                if (!destRoomId.isEmpty()) {
                    w.currentRoom = destRoomId;
                    w.updateRoomUi();
                }
            });
            elevatorSystem->bindPuzzles();
            elevatorSystem->bindEvents();
            w.inventory->context().dynamicCodes = &roomManager->dynamicCodes();
            if (w.sidebar != nullptr)
                w.sidebar->bindMiniMap(roomManager.get(), w.camera, &w.mapState);

            // 转动魔方：站在被旋转的楼层上时，玩家跟着楼层一起转过去。
            roomManager->events().on(QStringLiteral("floors.rotated"), [this] {
                // 控制室即使不跟着楼层转，也能感到震动。读档只恢复布局。
                if (!restoringSave)
                    w.cubeShakeClock.start();
                if (w.camera == nullptr || roomManager == nullptr)
                    return;
                Room *room = roomManager->room(w.currentRoom);
                if (room == nullptr
                    || !roomManager->levelRotates(room->def.cell[2])) {
                    return;
                }
                const Transform world = w.camera->getGlobalTransform()
                    * roomManager->floorsRotationWorldDelta();
                w.player.applyWorldTransform(w.stage, w.camera, world);
                w.setHoveredTarget(-1);
                w.updateRoomUi();
            });
        }

        storyDirector = w.createStoryDirector();
        const QString storyFile = resolveAssetPath("assets/story/plots.json");
        if (!storyFile.isEmpty()) {
            storyDirector->loadCatalog(QFileInfo(storyFile).absolutePath());
            storyDirector->installTriggers();
        } else {
            qWarning() << "story data not found";
        }

        w.bindPuzzles();

        const Transform defaultCam = lookAtTransform({800.0f, -500.0f, -700.0f},
                                                     {-600.0f, -300.0f, 400.0f});
        w.camera->setTransform(defaultCam);
        w.camera->updatePosition(defaultCam);
    }

    if (roomManager != nullptr) {
        w.stage->renderSceneFrame();
        if (Room *r = roomManager->roomAt(w.camera->camInfo.pos))
            w.currentRoom = r->def.id;
        qDebug() << "current room:" << w.currentRoom;
    } else {
        w.stage->buildStaticBVH();
    }
    w.updateRoomUi();

    saveController = std::make_unique<SaveController>(w);
    sceneReady = true;
    DevHooks::startup(w);
    loadingPage->setProgress(100);
    if (pendingEntry) {
        auto resume = std::exchange(pendingEntry, {});
        resume();
    }
}

bool GameSession::enterGame(GameEntry entry, const QString &slotId, int nodeId,
                           QString *errorMessage)
{
    if (entry == GameEntry::NewGame) {
        resetWorld();
        beginNewGame();
        if (w.rootStack != nullptr)
            w.rootStack->setCurrentIndex(0);
        w.updateMouseCapture();
        if (storyDirector != nullptr)
            storyDirector->startIntro();
        return true;
    }

    if (!loadTimelineNode(slotId, nodeId, errorMessage))
        return false;
    if (w.rootStack != nullptr)
        w.rootStack->setCurrentIndex(0);
    w.updateMouseCapture();
    w.showGameNotice(QStringLiteral("存档已读取。"), 1800);
    return true;
}

void GameSession::resetWorld(bool nextLoop)
{
    autoSavePending = false;
    if (!nextLoop) {
        runClock.invalidate();
        savedRunMs = 0;
        runLoaded = false;
    }
    const int previousLoop = w.worldState.loopCount();
    w.worldState.restoreState(QJsonObject());
    if (nextLoop)
        w.worldState.setCounter("loop.count", previousLoop);

    w.inventory->restore({}, -1);
    w.hasSavedStoryCamera = false;

    w.mapState.clear();
    w.photoWidget->clearPhotos();

    if (roomManager != nullptr) {
        roomManager->setFloorsRotated(false);
        // 机关全部重建：门/挡板/拾取等运行时状态也要回到开局。
        roomManager->resetPuzzles();
        const QList<RoomManager::BlockerState> blockers =
            roomManager->blockerStates();
        for (const RoomManager::BlockerState &blocker : blockers)
            roomManager->setBlockerEnabled(blocker.room, blocker.marker, true);
        roomManager->syncStairBlockers();
        if (DoorSystem *doorSystem = roomManager->doorSystem()) {
            for (Door *door : doorSystem->doors()) {
                const bool locked = !door->lockType().isEmpty();
                door->restoreState(
                    locked ? DoorState::Locked : DoorState::Closed,
                    locked ? 0 : 1);
                doorSystem->syncCollider(door);
            }
        }
        roomManager->applyInteractionFacts(w.worldState);
        w.bindPuzzles();
    }
    if (elevatorSystem != nullptr) {
        elevatorSystem->reset();
        elevatorSystem->bindPuzzles();
    }

    // 重建世界时 setFloorsRotated(false) 也可能发布 floors.rotated。
    w.cubeShakeClock.invalidate();
    w.updateSceneShake();
    w.player.stopMotion();
    w.setHoveredTarget(-1);
    if (w.stage && w.camera && roomManager) {
        if (nextLoop)
            roomManager->events().publish("loop.advanced");
        w.player.applyWorldTransform(w.stage, w.camera, newGameSpawnTransform());
        if (Room *spawnRoom = roomManager->roomAt(w.camera->camInfo.pos))
            w.currentRoom = spawnRoom->def.id;
        w.updateRoomUi();
    }
}
