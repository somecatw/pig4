#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <functional>
#include <memory>

class MainWindow;
class RoomManager;
class ElevatorSystem;
class StoryDirector;
class SceneLoadingPage;
class SaveController;
class SaveTimelineView;
class AutoSaveBanner;

QString resolveAssetPath(const QString &rel);

// 一个窗口对应一份酒店场景。新游戏/循环重置世界，读档复用已装配的场景。
class GameSession final : public QObject
{
public:
    explicit GameSession(MainWindow &window);
    ~GameSession() override;

    void start(bool skipTitle);
    bool ready() const { return sceneReady; }
    RoomManager *rooms() const { return roomManager.get(); }
    StoryDirector *story() const { return storyDirector.get(); }
    ElevatorSystem *elevator() const { return elevatorSystem.get(); }

    enum class GameEntry { NewGame, Load };
    void requestGameEntry(GameEntry entry, const QString &slotId = {}, int nodeId = 1);
    void openSaveTimeline();
    QString notesPath() const;
    void requestAutoSave();
    void cancelAutoSave() { autoSavePending = false; }
    void flushAutoSave();
    bool saveGame(const QString &path, QString *error = nullptr);
    bool loadGame(const QString &path, QString *error = nullptr);

private:
    friend class SaveController;
    friend class DevHooks;
    MainWindow &w;
    std::unique_ptr<RoomManager> roomManager;
    std::unique_ptr<ElevatorSystem> elevatorSystem;
    std::unique_ptr<StoryDirector> storyDirector;
    std::unique_ptr<SaveController> saveController;
    SceneLoadingPage *loadingPage = nullptr;
    bool sceneReady = false;
    bool sceneFailed = false;
    std::function<void()> pendingEntry;
    void startSceneLoad(bool immediate);
    void advanceSceneLoad(bool immediate);
    void finishSceneLoad();
    void failSceneLoad();
    bool enterGame(GameEntry entry, const QString &slotId = {}, int nodeId = 1,
                   QString *errorMessage = nullptr);
    void resetWorld(bool nextLoop = false);
    void beginNewGame();

    // 时间线、开局快照和计时属于当前游戏会话。循环重开时保留。
    QString activeSlotId;
    bool hasNewGameRoot = false;
    QJsonObject newGameRootState;
    QString newGameRootRoom;
    QDateTime newGameStartedAt;
    QElapsedTimer runClock;
    qint64 savedRunMs = 0;
    bool runLoaded = false;
    qint64 runTimeMs() const;
    bool autoSavePending = false;
    bool restoringSave = false;
    AutoSaveBanner *autoSaveBanner = nullptr;
    SaveTimelineView *saveTimelineView = nullptr;
    void closeSaveTimeline();
    void movePendingNotesToSlot(const QString &slotId);
    enum class SaveKind { Manual, Auto };
    bool saveToTimeline(QString *errorMessage = nullptr, SaveKind kind = SaveKind::Manual);
    bool loadTimelineNode(const QString &slotId, int nodeId, QString *errorMessage = nullptr);
};
