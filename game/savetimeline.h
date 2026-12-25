#ifndef SAVETIMELINE_H
#define SAVETIMELINE_H

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QString>

#include <functional>

#include "overlayui.h"
#include "saveslot.h"

class QGraphicsScene;
class QGraphicsView;
class QGraphicsPathItem;
class QLabel;
class QPushButton;
class QTabBar;
class TimelineGraphicsView;

// 存档/读档合并界面：横轴是树深度（时间），纵轴是分支。
// 只负责展示与选择；真正的保存/读取由 MainWindow 在关闭界面后执行
// （缩略图需要干净的 3D 帧，SaveController 也要求 overlay 已关闭）。
class SaveTimelineView : public OverlayContent
{
    Q_OBJECT
public:
    // pendingStartedAt 有效时，列表最前面是一条“尚未落盘”的新游戏时间线，
    // 只有一个不可写的根节点（新建游戏）；真正保存后才创建槽位文件。
    SaveTimelineView(const QString &currentSlotId, bool inGame,
                     const QDateTime &pendingStartedAt = QDateTime(),
                     QWidget *parent = nullptr);
    ~SaveTimelineView() override;

    bool blocksSidebar() const override { return true; }
    int backdropOpacity() const override { return 160; }

    // 供调试钩子使用：选中某个节点（不读档）。
    void selectNode(int nodeId);
    // 重新统计 saves/ 总占用（删除节点/槽位或外部写文件后调用）。
    void refreshStorageSize();

signals:
    void saveRequested();
    void loadRequested(const QString &slotId, int nodeId);
    // 节点/槽位删除后发出；MainWindow 用它回收无引用的媒体文件。
    void storageChanged();

protected:
    bool handleContentKey(QKeyEvent *evt) override;
    void resizeEvent(QResizeEvent *evt) override;

private:
    void reloadSlots();
    void openSlot(const QString &slotId);
    void rebuildScene();
    void updatePreview();
    void updateActions();
    void updateEdgeHighlight();
    void requestLoad();
    void deleteSelectedNode();
    void deleteShownSlot();
    void askConfirm(const QString &title, const QString &text,
                    std::function<void()> onAccept);
    void showMessage(const QString &title, const QString &text);
    void finishConfirm(bool accepted);
    QString slotDisplayName(const SaveSlotInfo &info) const;

    SaveSlotStore m_store;
    QString m_currentSlot;
    bool m_inGame = false;
    QDateTime m_pendingStartedAt;
    bool m_showingPending = false;
    QList<SaveSlotInfo> m_slots;
    QList<QString> m_tabIds;
    SaveSlotStore::SlotData m_data;
    QString m_shownSlot;

    QGraphicsScene *m_scene = nullptr;
    TimelineGraphicsView *m_view = nullptr;
    // 子节点 id → 它到父节点的连线，选中变化时换笔。
    QHash<int, QGraphicsPathItem *> m_edges;
    QTabBar *m_slotTabs = nullptr;
    QLabel *m_emptyHint = nullptr;
    QLabel *m_previewImage = nullptr;
    QLabel *m_previewTitle = nullptr;
    QLabel *m_previewMeta = nullptr;
    QLabel *m_sizeLabel = nullptr;
    QPushButton *m_loadButton = nullptr;
    QPushButton *m_saveButton = nullptr;
    QPushButton *m_deleteNodeButton = nullptr;
    QPushButton *m_deleteSlotButton = nullptr;
    int m_selectedNode = -1;
    QPointer<QWidget> m_confirmPanel;
    std::function<void()> m_confirmAction;
};

#endif // SAVETIMELINE_H
