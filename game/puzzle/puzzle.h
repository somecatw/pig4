#ifndef PUZZLE_H
#define PUZZLE_H

#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <functional>
#include "buildingmanifest.h"

class DynamicCodeRegistry;
class MeshActor;
class WorldState;
class PuzzleView;
class QWidget;
class Stage3D;

// 一个逻辑实例可绑定多张 sprite。主 marker 仍是存档标识。
// 每种机关的规则、提示、事件和道具交互全部由各自子类维护。
class Puzzle : public QObject
{
    Q_OBJECT
public:
    Puzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent = nullptr);
    ~Puzzle() override = default;

    const QString &roomId() const { return m_roomId; }
    const QString &markerId() const { return m_markerId; }
    const QString &kind() const { return m_kind; }
    MeshActor *sprite() const { return m_sprite; }
    MeshActor *sprite(const QString &marker) const { return m_surfaces.value(marker).actor; }
    bool bindSprite(const QString &marker, MeshActor *actor);
    // 所有 marker 绑定完毕后调用。新游戏会重建 Puzzle，场景网格则会复用。
    virtual void prepareSurfaces(Stage3D *) {}
    virtual void onRoomEntered(const QString &) {}

    // 机关查询世界事实/resolver 用；RoomManager 创建时注入。
    WorldState *worldState() const { return m_world; }
    void setWorldState(WorldState *world) { m_world = world; }

    // 墙上的展示物：只更新世界贴图，不进准星、不打开界面。
    // building.json 写 "display": true，或子类构造时 setDisplay(true)。
    bool isDisplay() const { return m_display; }

    // 是否参与准星射线命中（展示物、解开且不再允许复查、或电视开机后返回 false）。
    virtual bool targetable() const { return !m_display; }
    // 共用同一实例的多个入口可以分别失效。
    virtual bool targetableAt(const QString &) const { return targetable(); }
    // 准星悬停时是否给世界 sprite 描高亮。
    virtual bool highlightsOnHover() const { return m_highlight; }
    // 准星提示文本（不含 "[F] " 前缀）；返回空串表示只高亮不提示按键。
    virtual QString promptText(const QString &selectedItemId) const;
    virtual QString promptAt(const QString &, const QString &item) const { return promptText(item); }
    // 槽位类机关：当前是否持有某件道具（predicate 的 placed.* resolver 查这里）。
    virtual bool holdsItem(const QString &itemId) const
    {
        Q_UNUSED(itemId);
        return false;
    }
    // F3 调试叠层附加状态文本（如 "Solved"）。
    virtual QString debugStateText() const { return {}; }

    // 玩家按 F 交互的统一入口；默认行为是请求打开全屏操作界面。
    virtual void interact(const QString &selectedItemId);
    virtual void interactAt(const QString &marker, const QString &item);
    void debugActivateAt(const QString &marker);

    // 供调试入口（PIG4_OPEN_PUZZLE）直接触发机关。展示物没有界面可开。
    virtual void debugActivate()
    {
        if (!m_display)
            emit openViewRequested();
    }

    // 全屏操作界面；无界面的机关返回 nullptr。
    virtual PuzzleView *createView(QWidget *parent)
    {
        Q_UNUSED(parent);
        return nullptr;
    }
    virtual PuzzleView *createView(QWidget *parent, const QString &) { return createView(parent); }

    // 同步 3D 世界里的 sprite 外观。
    virtual void applyWorldAppearance(MeshActor *sprite);
    void setWorldTexture(const QImage &image);
    void setWorldTexture(const QString &marker, const QImage &image);
    // 动画只提交当前帧的绘制参数。按值捕获，不能引用可能因读档而销毁的 Puzzle。
    void setWorldFrame(std::function<QImage()> draw);

    // 读档后刷新世界外观/定时器；默认等同于 applyWorldAppearance()。
    virtual void refreshWorldState();

    // 动态随机密码接口：需要局内随机密码并与道具/线索共享的机关覆写这三个虚函数。
    // codeId() 返回共享键（为空表示不使用动态密码）；
    // generateRandomPassword() 用 C++ 逻辑生成随机密码并 dump 为字符串；
    // applyDynamicPassword() 在新开局生成或读档恢复后接收密码字符串。
    virtual QString codeId() const { return {}; }
    virtual QString generateRandomPassword() const { return {}; }
    virtual void applyDynamicPassword(const QString &password)
    {
        Q_UNUSED(password);
    }
    // 需要同时读取多个动态密码键的机关可覆写此钩子。
    virtual void bindDynamicCodes(const DynamicCodeRegistry *codes)
    {
        Q_UNUSED(codes);
    }

    // 每个 puzzle 自己负责的持久状态。基类不保存任何字段；子类按需
    // 追加盘面、槽位、密码、开关等。未知字段应忽略，便于旧存档兼容。
    virtual QJsonObject saveState() const { return {}; }
    virtual bool restoreState(const QJsonObject &state,
                              QString *errorMessage = nullptr)
    {
        Q_UNUSED(state);
        if (errorMessage != nullptr)
            errorMessage->clear();
        return true;
    }

signals:
    void openViewRequested(const QString &marker = {});
    void closeViewRequested();
    void eventPublished(const QString &event);
    void noticeRequested(const QString &text, int durationMs = 2200);
    void itemGranted(const QString &itemId);
    void itemConsumed(const QString &itemId);

protected:
    QString m_roomId;
    QString m_markerId;
    QString m_kind;
    MeshActor *m_sprite = nullptr;
    WorldState *m_world = nullptr;
    bool m_highlight = true;
    bool m_display = false;
    void setWorldMaterial(const QString &marker, int materialId);

    void setDisplay(bool display) { m_display = display; }

private:
    struct Surface {
        MeshActor *actor = nullptr;
        int materialId = -1;
    };
    QHash<QString, Surface> m_surfaces;
};

// 没有导出 PNG 的 puzzle sprite 初始占位图，供 RoomManager 创建网格用。
QImage initialPuzzleSpriteImage(const PuzzleDef &def);
Puzzle *createPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // PUZZLE_H
