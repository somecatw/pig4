#ifndef PUZZLEUI_H
#define PUZZLEUI_H

#include <QImage>
#include <QMetaType>
#include <QString>
#include <QVariant>
#include <QWidget>

#include "overlayui.h"

class QKeyEvent;
class PlayerController;

// puzzle view 与 puzzle 之间的通用事件信封。
// type 由具体 view 定义；payload 放该事件需要的字段。
struct PuzzleViewEvent
{
    QString type;
    QVariantMap payload;
};
Q_DECLARE_METATYPE(PuzzleViewEvent)

// 每种 puzzle 的操作界面继承这个类，作为内容挂进 StageOverlay。
// 模态输入拦截和背景由 StageOverlay 统一处理。
class PuzzleView : public OverlayContent
{
    Q_OBJECT
public:
    explicit PuzzleView(QWidget *parent = nullptr);
    ~PuzzleView() override = default;

    virtual void activateKey(int) {}
    // 场景内操作可保持鼠标捕获，逐帧消费视角输入，玩家本人不移动。
    virtual bool usesMouseLook() const { return false; }
    virtual void stepMouseLook(PlayerController &) {}
    // 数字交给 activateKey，Esc 由 OverlayContent 关闭。
    bool handleContentKey(QKeyEvent *evt) override;

    // 2D 操作界面中真正代表 puzzle 外观的那块区域。
    virtual QWidget *appearanceWidget() const;
    QImage renderAppearance() const;
    // 2D 外观变化时调用；MainWindow 会把它同步到 3D sprite 的贴图。
    void syncAppearance();

protected:
    // 点击画面（appearanceWidget）以外的空白区域关闭界面。
    void mousePressEvent(QMouseEvent *evt) override;

public slots:
    // puzzle 通过这个入口把状态/提示推给 view；具体 view 自行解释。
    // view 不需要知道发送者，也不需要 include puzzle.h。
    virtual void applyEvent(const PuzzleViewEvent &event) { Q_UNUSED(event); }

signals:
    void appearanceChanged(const QImage &image);
    // view 只发“用户做了什么”的语义事件，不直接调用 puzzle 逻辑。
    void viewEvent(const PuzzleViewEvent &event);
};

#endif // PUZZLEUI_H
