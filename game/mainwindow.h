#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QImage>
#include <QLabel>
#include <QMainWindow>
#include <QTimer>
#include "gameui.h"
#include "item.h"
#include "itemdb.h"
#include "map/mapstate.h"
#include "playercontroller.h"
#include "roommanager.h"
#include "stage3d.h"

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
class QStackedWidget;
class CastView;
class TitleView;
class DevHooks;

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
    void keyPressEvent(QKeyEvent *evt) override;
    void keyReleaseEvent(QKeyEvent *evt) override;
    void mousePressEvent(QMouseEvent *evt) override;
    void mouseReleaseEvent(QMouseEvent *evt) override;
    void mouseMoveEvent(QMouseEvent *evt) override;

private:
    friend class DevHooks;
    friend class SaveController;

    Ui::MainWindow *ui = nullptr;
    QLabel *fpsLabel = nullptr;
    QTimer *timer = nullptr;

    Stage3D *stage = nullptr;
    Camera *camera = nullptr;
    GameSidebar *sidebar = nullptr;
    DialogueBar *dialogueBar = nullptr;
    DebugOverlay *debugOverlay = nullptr;
    StageOverlay *stageOverlay = nullptr;
    PuzzleView *activePuzzleView = nullptr;
    Puzzle *activePuzzle = nullptr;
    ItemDetailView *itemDetailView = nullptr;
    StoryView *storyView = nullptr;
    MapView *mapView = nullptr;
    OptionsOverlay *optionsOverlay = nullptr;
    QStackedWidget *rootStack = nullptr;
    TitleView *titleView = nullptr;
    CastView *castView = nullptr;
    bool hasSavedStoryCamera = false;
    Transform savedStoryCamera;
    QLabel *roomLabel = nullptr;

    ItemDatabase itemDb;
    ItemViewContext itemViewContext;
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

    void updateFpsLabel();
    void maybeRefreshDebugOverlay();
    void updateDebugOverlay();
    void updateRoomUi();
    void showGameNotice(const QString &text, int durationMs = 2200);

    // 全屏内容统一入口：冻结/恢复玩家、准星、侧栏，再交给 StageOverlay。
    void showOverlay(OverlayContent *content);
    void hideOverlay(OverlayContent *content);

    // 准星射线与按 F 交互。
    void updateInteraction();
    void setHoveredTarget(int index);
    void refreshHoveredPrompt();
    void setTargetHighlight(const InteractTarget &target, bool on);
    bool raycastTarget(const InteractTarget &target, const Ray &ray, float &dis) const;
    void interactHovered();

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
    void openPuzzle(Puzzle *puzzle);
    void closePuzzle();
    void openMap();
    void closeMap();
    void openOptionsMenu();
    void closeOptionsMenu();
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
