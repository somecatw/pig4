#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDateTime>
#include <QImage>
#include <QJsonObject>
#include <QLabel>
#include <QMainWindow>
#include <QTimer>
#include <QElapsedTimer>
#include <memory>
#include "gameui.h"
#include "gamesettings.h"
#include "item.h"
#include "itemdb.h"
#include "mediapool.h"
#include "worldstate.h"
#include "map/mapstate.h"
#include "playercontroller.h"
#include "roommanager.h"
#include "stage3d.h"
#ifdef Q_OS_ANDROID
#include "androidcpuaffinity.h"
#include "androidframehints.h"
#endif

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class DialogueBar;
class ElevatorSystem;
class OverlayContent;
class Puzzle;
class PuzzleView;
class ItemDetailView;
class StageOverlay;
class StoryDirector;
class StoryView;
class SaveController;
class MapView;
class OptionsOverlay;
class AndroidVsync;
class QStackedWidget;
class QCloseEvent;
class CastView;
class TitleView;
class SaveTimelineView;
class DevHooks;
class TouchControls;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    void updateFrame();

    bool saveGame(const QString &path, QString *errorMessage = nullptr);
    bool loadGame(const QString &path, QString *errorMessage = nullptr);

protected:
#ifdef Q_OS_ANDROID
    bool event(QEvent *event) override;
#endif
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *evt) override;
    void keyPressEvent(QKeyEvent *evt) override;
    void keyReleaseEvent(QKeyEvent *evt) override;
    void mousePressEvent(QMouseEvent *evt) override;
    void mouseReleaseEvent(QMouseEvent *evt) override;
    void mouseMoveEvent(QMouseEvent *evt) override;

private:
    friend class DevHooks;
    friend class SaveController;

    Ui::MainWindow *ui = nullptr;
    QTimer *timer = nullptr;
#ifdef Q_OS_ANDROID
    std::unique_ptr<AndroidVsync> vsync;
    double mainCpuMs = 0.0;
#endif
    QElapsedTimer alarmClock;
    QElapsedTimer cubeShakeClock;
    qreal storyOffsetY = 0;
    void updateSceneShake();

    Stage3D *stage = nullptr;
#ifdef Q_OS_ANDROID
    AndroidCpuAffinity cpuAffinity;
    AndroidFrameHints frameHints;
    TouchControls *touchControls = nullptr;
#endif
    Camera *camera = nullptr;
    GameSidebar *sidebar = nullptr;
    DialogueBar *dialogueBar = nullptr;
    DebugOverlay *debugOverlay = nullptr;
    StageOverlay *stageOverlay = nullptr;
    // 相册/笔记用的第二层（只允许叠在机关全屏之上）。
    StageOverlay *metaOverlay = nullptr;
    QWidget *topBar = nullptr;
    QWidget *topActions = nullptr;
    QWidget *photoFlash = nullptr;
    PuzzleView *activePuzzleView = nullptr;
    Puzzle *activePuzzle = nullptr;
    ItemDetailView *itemDetailView = nullptr;
    StoryView *storyView = nullptr;
    SaveTimelineView *saveTimelineView = nullptr;
    MapView *mapView = nullptr;
    OptionsOverlay *optionsOverlay = nullptr;
    QStackedWidget *rootStack = nullptr;
    TitleView *titleView = nullptr;
    CastView *castView = nullptr;
    bool hasSavedStoryCamera = false;
    Transform savedStoryCamera;
    QLabel *roomLabel = nullptr;

    // 游戏页鼠标捕获：光标隐藏并钉在画面中心，移动直接转视角。
    // 打开任意全屏界面、进标题/演职员表或窗口失焦时释放。
    bool m_mouseCaptured = false;
    bool m_warpingMouse = false;
    bool m_ignoreNextMove = false;

    ItemDatabase itemDb;
    ItemViewContext itemViewContext;
    WorldState worldState;
    GameSettings gameSettings;
    QList<PhotoEntry> photos;
    QString activeSlotId;
    // 新游戏开局快照：首次保存时作为时间线的“新建游戏”根节点。
    bool hasNewGameRoot = false;
    QJsonObject newGameRootState;
    QString newGameRootRoom;
    QDateTime newGameStartedAt;
    bool autoSavePending = false;
    bool restoringSave = false;
    AutoSaveBanner *autoSaveBanner = nullptr;
    QElapsedTimer runClock;
    qint64 savedRunMs = 0;
    bool runLoaded = false;
    qint64 runTimeMs() const;
    RoomManager *roomManager = nullptr;
    ElevatorSystem *elevatorSystem = nullptr;
    StoryDirector *storyDirector = nullptr;
    SaveController *saveController = nullptr;
    PlayerController player;
    MapState mapState;

    QString activeItemId;
    QStringList inventory;
    int inventoryIndex = 0;
    int inventoryPage = 0;
    QString currentRoom;
    int hoveredTarget = -1;
    qint64 lastDebugUpdateMs = 0;
    // 主循环实际帧率（墙钟统计，F3 显示用）。
    qint64 fpsWindowStartMs = 0;
    int fpsWindowFrames = 0;
    double actualFps = 0.0;

    bool mouseCaptureDesired() const;
    void updateMouseCapture();

    void setDebugInfoEnabled(bool enabled);
    void maybeRefreshDebugOverlay();
    void updateDebugOverlay();
    void updateRoomUi(const QString &passageFrom = {});
    void showGameNotice(const QString &text, int durationMs = 2200);

    // 全屏内容统一入口：冻结/恢复玩家、准星、侧栏，再交给 StageOverlay。
    void showOverlay(OverlayContent *content);
    void hideOverlay(OverlayContent *content);

    // meta 层：相册/笔记。只允许在无全屏内容或机关视图上打开。
    void showMetaOverlay(OverlayContent *content);
    void closeMetaOverlay();
    void updateTopActionsEnabled();
    bool metaOverlayAllowed() const;

    // 相册与拍照。
    void openAlbum();
    void takePhoto();
    QStringList livePhotoRefs() const;

    // 槽位级笔记；首次存档时把 pending 文件搬进槽位目录。
    void openNotes();
    void movePendingNotesToSlot(const QString &slotId);

    // 准星射线与按 F 交互。
    void updateInteraction();
    void setHoveredTarget(int index);
    void refreshHoveredPrompt();
    void setTargetHighlight(const InteractTarget &target, bool on);
    bool raycastTarget(const InteractTarget &target, const Ray &ray, float &dis) const;
    // 交互物的前置条件（代码规则，不满足时静默跳过：无高亮/无提示/F 无效）。
    bool targetAvailable(const InteractTarget &target) const;
    void interactHovered();
    ItemRoomAction selectedRoomAction() const;
    void useItemInRoom();

    // 背包与道具查看/组合。背包只保存 item id。
    QString selectedItemId() const;
    void addItem(const QString &id);
    bool removeItem(const QString &id);
    void refreshInventoryUi();
    void cycleInventory(int delta);
    void selectInventoryPage(int page);
    void openItemDetail();
    void closeItemDetail();
    void combineItem(const QString &otherId);

    // Puzzle 全屏操作界面与剧情转发。
    void bindPuzzles();
    void openPuzzle(Puzzle *puzzle, const QString &marker = {});
    void closePuzzle();
    void openMap();
    void closeMap();
    void openOptionsMenu();
    void closeOptionsMenu();
    // 统一进入游戏：新游戏重置世界并出生，读档应用时间线节点。
    enum class GameEntry { NewGame, Load };
    bool enterGame(GameEntry entry, const QString &slotId = QString(),
                   int nodeId = 1, QString *errorMessage = nullptr);
    void resetWorld(bool nextLoop = false);

    // 存档时间线：槽位/节点由 SaveSlotStore 管理；保存/读取在关闭界面后执行。
    void beginNewGame();
    void openSaveTimeline();
    void closeSaveTimeline();
    enum class SaveKind { Manual, Auto };
    bool saveToTimeline(QString *errorMessage = nullptr, SaveKind kind = SaveKind::Manual);
    void requestAutoSave();
    void flushAutoSave();
    bool loadTimelineNode(const QString &slotId, int nodeId,
                          QString *errorMessage = nullptr);
    void playStoryRequest(const QString &request);
};

namespace pig4_detail {
// 链接期布局哨兵：main.cpp 和 mainwindow.cpp 必须对 MainWindow 的 sizeof 达成一致。
template<unsigned Size>
struct MainWindowLayoutGuard {
    static void check();
};
}
#endif // MAINWINDOW_H
