#ifndef GAMEUI_H
#define GAMEUI_H

#include <QImage>
#include <QList>
#include <QPoint>
#include <QString>
#include <QWidget>

class Camera;
class DialoguePanel;
class MapState;
class MiniMapWidget;
class QEvent;
class QLabel;
class QTimer;
class QToolButton;
class RoomManager;
class QVariantAnimation;

class AutoSaveBanner final : public QWidget
{
public:
    explicit AutoSaveBanner(QWidget *parent);
    void play();

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QVariantAnimation *m_animation;
};

// 底部剧情/提示条。speaker 为空时就是旁白，不占说话人位置。
// durationMs <= 0 表示等待玩家按 F/Space 推进。
class DialogueBar : public QWidget
{
    Q_OBJECT
public:
    explicit DialogueBar(QWidget *parent = nullptr);

    void showLine(const QString &speaker, const QString &text, int durationMs = 0);
    void showNotice(const QString &text, int durationMs = 2200, bool compact = false);
    void clearLine();

    bool awaitingAdvance() const { return m_waiting; }
    bool advance();

private:
    DialoguePanel *m_panel = nullptr;
    QTimer *m_hideTimer = nullptr;
    bool m_waiting = false;
};

// Minecraft F3 风调试叠层：两列等宽字的只读信息，不接收鼠标。
// 内容由 MainWindow 每帧/定时填充，这里只负责排版和样式。
class DebugOverlay : public QWidget
{
public:
    explicit DebugOverlay(QWidget *parent = nullptr);

    void setColumns(const QString &left, const QString &right);

private:
    QLabel *m_left = nullptr;
    QLabel *m_right = nullptr;
};

class InventoryWidget;
class ItemDatabase;

// 侧栏只负责组合地图与背包。
class GameSidebar : public QWidget
{
    Q_OBJECT
public:
    GameSidebar(ItemDatabase &items, QWidget *parent);
    InventoryWidget *inventory() const { return m_inventory; }
    void bindMiniMap(RoomManager *roomManager, Camera *camera, const MapState *state);
    void refreshMiniMap();

signals:
    void mapRequested();

private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    MiniMapWidget *m_miniMap = nullptr;
    InventoryWidget *m_inventory = nullptr;
};

#endif // GAMEUI_H
