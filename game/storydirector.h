#ifndef STORYDIRECTOR_H
#define STORYDIRECTOR_H

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>
#include "mathbase.h"

class ItemCatalog;
class RoomManager;
class StageOverlay;
class StoryCatalog;
class StoryView;
struct InventoryItem;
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
        const ItemCatalog *itemCatalog = nullptr;
        std::function<QString()> currentRoom;
        std::function<const QList<InventoryItem> &()> inventory;
        std::function<void(StoryView *)> showStoryOverlay;
        std::function<void(StoryView *)> hideStoryOverlay;
        std::function<void(const QString &text, int durationMs)> showNotice;
        std::function<void(const QString &id, const QString &name, const QImage &icon)> grantItem;
        std::function<void(const Vec3 &pos, const std::optional<Vec3> &lookAt)> teleportPlayer;
        std::function<void(const Vec3 &pos, const Vec3 &lookAt)> setStoryCamera;
        std::function<void()> resetStoryCamera;
        std::function<void()> showCast;
    };

    explicit StoryDirector(Context ctx, QObject *parent = nullptr);
    ~StoryDirector() override;

    bool loadCatalog(const QString &storyDir);
    void installTriggers();

    void playRequest(const QString &request);
    void startIntro();
    void checkRoomTriggers();
    void closeActiveStory();

    // 剧情进度：一次性 trigger、开场标记和已完成模块。
    QJsonObject saveState() const;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr);

private:
    void startScript(const StoryScript &script);
    bool triggersSuppressed() const;
    QString triggerKey(const StoryTriggerDef &trigger) const;
    bool tryFireTrigger(const StoryTriggerDef &trigger);

    void handleCommand(const StoryCommand &command, const QString &storyKey);
    void cmdTeleport(const StoryCommand &command, const QString &storyKey);
    void cmdGiveItem(const StoryCommand &command, const QString &storyKey);
    void cmdSetDoorState(const StoryCommand &command, const QString &storyKey);
    void cmdLockDoor(const StoryCommand &command, const QString &storyKey);
    void cmdUnlockDoor(const StoryCommand &command, const QString &storyKey);
    void cmdShowPortraits(const StoryCommand &command, const QString &storyKey);
    void cmdClearPortraits(const StoryCommand &command, const QString &storyKey);
    void cmdShowCg(const StoryCommand &command, const QString &storyKey);
    void cmdClearCg(const StoryCommand &command, const QString &storyKey);
    void cmdSetCamera(const StoryCommand &command, const QString &storyKey);
    void cmdResetCamera(const StoryCommand &command, const QString &storyKey);
    void cmdShowCast(const StoryCommand &command, const QString &storyKey);
    void applyDoorAction(const StoryCommand &command, const QString &storyKey,
                         const QString &action);

    Context m_ctx;
    StoryCatalog *m_catalog = nullptr;
    bool m_introStarted = false;
    QStringList m_pendingNotices;
    QSet<QString> m_firedTriggers;
    QSet<QString> m_completedKeys;
    QString m_activeKey;
    bool m_cameraOverridden = false;
};

#endif // STORYDIRECTOR_H
