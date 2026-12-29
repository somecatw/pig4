#ifndef STORYDIRECTOR_H
#define STORYDIRECTOR_H

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>
#include <memory>
#include <vector>
#include "mathbase.h"
#include "story/storyplot.h"

class RoomManager;
class Door;
class StageOverlay;
class WorldState;
class StoryCatalog;
class StoryView;
struct StoryCommand;
struct StoryScript;
struct StoryTriggerDef;

// 剧情编排器：管理 StoryCatalog、事件/房间触发器、开场剧情以及脚本命令表。
class StoryDirector : public QObject
{
    Q_OBJECT
public:
    struct Context
    {
        RoomManager *roomManager = nullptr;
        StoryView *storyView = nullptr;
        StageOverlay *stageOverlay = nullptr;
        WorldState *world = nullptr;
        std::function<QString()> currentRoom;
        std::function<void(StoryView *)> showStoryOverlay;
        std::function<void(StoryView *)> hideStoryOverlay;
        std::function<void(const QString &text, int durationMs)> showNotice;
        std::function<QString(const QString &id)> itemName;
        std::function<void(const QString &id)> grantItem;
        std::function<void(const QString &id)> consumeItem;
        std::function<void(const Vec3 &pos, const std::optional<Vec3> &lookAt)> teleportPlayer;
        std::function<void(const Vec3 &pos, const Vec3 &lookAt)> setStoryCamera;
        std::function<void()> resetStoryCamera;
        std::function<void()> showCast;
        std::function<void()> returnToTitle;
        // 剧情清空背包（例如迷失结局逃出火场后东西都丢了）。
        std::function<void()> clearInventory;
        std::function<void()> resetMap;
        // 危险区域检查用：玩家相机世界坐标、当前是否在游戏页。
        std::function<Vec3()> playerEye;
        std::function<bool(const QString &)> markerVisible;
        std::function<bool()> gameActive;
    };

    explicit StoryDirector(Context ctx, QObject *parent = nullptr);
    ~StoryDirector() override;

    bool loadCatalog(const QString &storyDir);
    void installTriggers();

    void playRequest(const QString &request);
    void startIntro();
    void checkRoomTriggers();
    void onRoomCrossed(const QString &from, const QString &to);
    // 返回 true 表示开门动作交给剧情选择处理。
    bool confirmDangerousDoor(Door *door);
    // 每帧检查需要跟踪玩家高度或视线的剧情。
    void checkPlayerTriggers();
    void closeActiveStory();

private:
    void startScript(const StoryScript &script);
    bool triggersSuppressed() const;
    QString triggerFact(const StoryTriggerDef &trigger) const;
    bool tryFireTrigger(const StoryTriggerDef &trigger);
    bool tryPlayPlot(const StoryPlot &plot, const StoryPlot::Request &request);

    void handleCommand(const StoryCommand &command, const QString &storyKey);
    void cmdTeleport(const StoryCommand &command, const QString &storyKey);
    void cmdGiveItem(const StoryCommand &command, const QString &storyKey);
    void cmdSetDoorState(const StoryCommand &command, const QString &storyKey);
    void cmdLockDoor(const StoryCommand &command, const QString &storyKey);
    void cmdUnlockDoor(const StoryCommand &command, const QString &storyKey);
    void cmdShowPortraits(const StoryCommand &command, const QString &storyKey);
    void cmdClearPortraits(const StoryCommand &command, const QString &storyKey);
    void cmdShowCg(const StoryCommand &command, const QString &storyKey);
    void cmdShake(const StoryCommand &command, const QString &storyKey);
    void cmdCgSequence(const StoryCommand &command, const QString &storyKey);
    void cmdClearCg(const StoryCommand &command, const QString &storyKey);
    void cmdSetBackground(const StoryCommand &command, const QString &storyKey);
    void cmdClearBackground(const StoryCommand &command, const QString &storyKey);
    void cmdSetCamera(const StoryCommand &command, const QString &storyKey);
    void cmdResetCamera(const StoryCommand &command, const QString &storyKey);
    void cmdShowCast(const StoryCommand &command, const QString &storyKey);
    void cmdReturnToTitle(const StoryCommand &command, const QString &storyKey);
    void cmdClearItems(const StoryCommand &command, const QString &storyKey);
    void cmdConsumeItem(const StoryCommand &command, const QString &storyKey);
    void applyDoorAction(const StoryCommand &command, const QString &storyKey,
                         const QString &action);

    void checkLockerElectricHazard();
    bool checkNorthStairs();

    Context m_ctx;
    Door *m_pendingDoor = nullptr;
    std::vector<std::unique_ptr<StoryPlot>> m_plots;
    StoryCatalog *m_catalog = nullptr;
    QStringList m_pendingNotices;
    QString m_activeKey;
    bool m_cameraOverridden = false;
};

#endif // STORYDIRECTOR_H
