#include "gamesession.h"
#include "mainwindow.h"
#include "overlayui.h"
#include "photowidget.h"
#include "savecontroller.h"
#include "savegame.h"
#include "saveslot.h"
#include "savetimeline.h"
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QStackedWidget>
#include <algorithm>

bool GameSession::saveGame(const QString &path, QString *errorMessage)
{
    if (saveController == nullptr) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("存档系统尚未初始化。");
        return false;
    }
    return saveController->save(path, errorMessage);
}

bool GameSession::loadGame(const QString &path, QString *errorMessage)
{
    if (saveController == nullptr) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("存档系统尚未初始化。");
        return false;
    }
    return saveController->load(path, errorMessage);
}

qint64 GameSession::runTimeMs() const
{
    if (savedRunMs < 0)
        return -1;
    return savedRunMs + (runClock.isValid() ? runClock.elapsed() : 0);
}

QString GameSession::notesPath() const
{
    return activeSlotId.isEmpty() ? SaveSlotStore::pendingNotesPath()
                                  : SaveSlotStore::slotNotesPath(activeSlotId);
}

void GameSession::movePendingNotesToSlot(const QString &slotId)
{
    const QString pending = SaveSlotStore::pendingNotesPath();
    if (!QFileInfo::exists(pending))
        return;

    const QString target = SaveSlotStore::slotNotesPath(slotId);
    if (QFile::exists(target)) {
        QFile::remove(pending);
        return;
    }
    if (!QFile::rename(pending, target)) {
        if (!QFile::copy(pending, target)) {
            qWarning() << "notes: cannot move pending notes to" << target;
            return;
        }
        QFile::remove(pending);
    }
}

void GameSession::beginNewGame()
{
    if (!runClock.isValid())
        runClock.start();
    activeSlotId.clear();
    hasNewGameRoot = false;
    newGameRootState = QJsonObject();
    newGameRootRoom.clear();
    // 旧的新游戏还没落盘就作废了，笔记一起清掉。
    QFile::remove(SaveSlotStore::pendingNotesPath());
    if (saveController == nullptr)
        return;

    newGameRootState = saveController->captureState();
    newGameRootRoom = w.currentRoom;
    newGameStartedAt = QDateTime::currentDateTime();
    hasNewGameRoot = !newGameRootState.isEmpty();
}

void GameSession::openSaveTimeline()
{
    if (w.stageOverlay == nullptr || w.stageOverlay->hasContent()
        || saveTimelineView != nullptr) {
        return;
    }
    saveTimelineView = new SaveTimelineView(activeSlotId, true,
                                            hasNewGameRoot ? newGameStartedAt
                                                           : QDateTime(),
                                            &w);
    connect(saveTimelineView, &OverlayContent::closeRequested,
            this, &GameSession::closeSaveTimeline);
    connect(saveTimelineView, &SaveTimelineView::saveRequested, this, [this] {
        closeSaveTimeline();
        QString error;
        if (saveToTimeline(&error))
            w.showGameNotice(QStringLiteral("已保存到时间线。"), 1800);
        else
            w.showGameNotice(error.isEmpty() ? QStringLiteral("保存失败。") : error,
                           2600);
    });
    connect(saveTimelineView, &SaveTimelineView::loadRequested, this,
            [this](const QString &slotId, int nodeId) {
        closeSaveTimeline();
        QString error;
        if (!enterGame(GameEntry::Load, slotId, nodeId, &error)) {
            w.showGameNotice(error.isEmpty() ? QStringLiteral("读取失败。") : error,
                           2600);
        }
    });
    connect(saveTimelineView, &SaveTimelineView::storageChanged, this, [this] {
        w.photoWidget->sweepOrphans();
    });
    w.showOverlay(saveTimelineView);
}

void GameSession::closeSaveTimeline()
{
    if (saveTimelineView == nullptr)
        return;
    SaveTimelineView *view = saveTimelineView;
    saveTimelineView = nullptr;
    w.hideOverlay(view);
    view->deleteLater();
}

void GameSession::requestAutoSave()
{
    // 读档恢复和调试预览不写入时间线。
    if (restoringSave || !runClock.isValid() || !w.rootStack || w.rootStack->currentIndex() != 0
        || qEnvironmentVariableIsSet("PIG4_STORY") || qEnvironmentVariableIsSet("PIG4_ROOM_SHOT")
        || qEnvironmentVariableIsSet("PIG4_OPEN_PUZZLE"))
        return;
    autoSavePending = true;
}

void GameSession::flushAutoSave()
{
    if (!autoSavePending) return;
    // 事件发布时门锁、背包和后续剧情可能还未处理完。回到实景后合并保存，
    // 让缩略图和实际玩家机位一致，避免把过场中的位置写入时间线。
    if (w.rootStack->currentIndex() != 0 || w.player.inPortalTransition()
        || (w.stageOverlay && w.stageOverlay->hasContent())
        || (w.metaOverlay && w.metaOverlay->hasContent()))
        return;
    autoSavePending = false;
    QString error;
    if (!saveToTimeline(&error, SaveKind::Auto)) {
        w.showGameNotice(QStringLiteral("自动存档失败。") + error, 3000);
        qWarning() << "Auto save failed:" << error;
        return;
    }
    if (!autoSaveBanner)
        autoSaveBanner = new AutoSaveBanner(w.stage);
    autoSaveBanner->play();
}

bool GameSession::saveToTimeline(QString *errorMessage, SaveKind kind)
{
    if (w.stageOverlay != nullptr && w.stageOverlay->hasContent()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("请先关闭当前界面再存档。");
        return false;
    }
    if (w.player.inPortalTransition()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("翻窗过场中不能存档。");
        return false;
    }
    if (saveController == nullptr || w.stage == nullptr) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("存档系统尚未初始化。");
        return false;
    }

    const QJsonObject state = saveController->captureState();
    const int seconds = int(std::max<qint64>(0, runTimeMs()) / 1000);
    QImage thumbnail;
    const QImage &saveFrame = w.stage->presentedFrame();
    if (!saveFrame.isNull()) {
        const QImage scaled = saveFrame.scaled(
            320, 180, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const QRect crop((scaled.width() - 320) / 2,
                         (scaled.height() - 180) / 2, 320, 180);
        thumbnail = scaled.copy(crop);
    }

    QString label = w.currentRoom;
    if (roomManager != nullptr) {
        if (Room *room = roomManager->room(w.currentRoom))
            label = roomDisplayLabel(room->def);
    }

    SaveSlotStore store;
    const QString nodeKind = kind == SaveKind::Auto ? QStringLiteral("auto") : QStringLiteral("manual");
    if (activeSlotId.isEmpty()) {
        SaveSlotInfo created;
        const bool createdSlot = hasNewGameRoot
            ? store.createSlot(newGameRootState, newGameRootRoom.isEmpty() ? w.currentRoom : newGameRootRoom,
                               QStringLiteral("新建游戏"), 0, QImage(), &created, errorMessage, newGameStartedAt)
            : store.createSlot(state, w.currentRoom, label, seconds, thumbnail, &created, errorMessage);
        if (!createdSlot)
            return false;
        activeSlotId = created.id;
        movePendingNotesToSlot(created.id);
        if (!hasNewGameRoot) {
            // 独立存档导入时，当前状态本身就是根节点。
            autoSavePending = false;
            return true;
        }
        hasNewGameRoot = false;
    }
    if (!store.appendNode(activeSlotId, state, nodeKind, w.currentRoom, label,
                          seconds, thumbnail, nullptr, errorMessage)) {
        return false;
    }
    autoSavePending = false;
    return true;
}

bool GameSession::loadTimelineNode(const QString &slotId, int nodeId,
                                  QString *errorMessage)
{
    if (w.stageOverlay != nullptr && w.stageOverlay->hasContent()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("请先关闭当前界面再读档。");
        return false;
    }
    if (saveController == nullptr) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("存档系统尚未初始化。");
        return false;
    }

    if (slotId.isEmpty()) {
        // 尚未落盘的新游戏根节点：直接应用开局快照。
        if (!hasNewGameRoot || nodeId != 1) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("新游戏存档节点已失效。");
            return false;
        }
        QJsonObject root = newGameRootState;
        root.insert(QStringLiteral("format"), QStringLiteral("pig4-save"));
        root.insert(QStringLiteral("version"), SaveGame::FormatVersion);
        return saveController->apply(root, errorMessage);
    }

    SaveSlotStore store;
    if (!store.setHead(slotId, nodeId, errorMessage))
        return false;
    QJsonObject state;
    if (!store.loadNodeState(slotId, nodeId, &state, errorMessage))
        return false;

    QJsonObject root = state;
    root.insert(QStringLiteral("format"), QStringLiteral("pig4-save"));
    root.insert(QStringLiteral("version"), SaveGame::FormatVersion);
    activeSlotId = slotId;
    hasNewGameRoot = false;
    return saveController->apply(root, errorMessage);
}
