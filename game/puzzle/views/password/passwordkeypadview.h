#ifndef PASSWORDKEYPADVIEW_H
#define PASSWORDKEYPADVIEW_H

#include "puzzleui.h"

class QKeyEvent;

// 密码器 view 的事件表：
//   out: key { label }
//   in:  setInput { text }
// view 只处理显示和输入；密码、清空键语义由 PasswordKeypadPuzzle 负责。
namespace PasswordKeypadViewEvents
{
inline constexpr auto Key = "key";
inline constexpr auto SetInput = "setInput";
inline constexpr auto Label = "label";
inline constexpr auto Text = "text";
} // namespace PasswordKeypadViewEvents

class PasswordKeypadView : public PuzzleView
{
    Q_OBJECT
public:
    explicit PasswordKeypadView(const QStringList &keys, int columns,
                                const QString &clearKey,
                                const QString &backspaceKey,
                                const QString &submitKey,
                                QWidget *parent = nullptr);

    void setInput(const QString &input);
    // 调试/键盘输入用；大小写不敏感，只接受 keys 中存在的标签。
    void activateKeyLabel(const QString &label);
    QWidget *appearanceWidget() const override { return m_panel; }

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

protected:
    bool handleContentKey(QKeyEvent *evt) override;

private:
    QWidget *m_panel = nullptr;
    QStringList m_keys;
    QString m_clearKey;
    QString m_backspaceKey;
    QString m_submitKey;

    void emitKey(const QString &label);
};

#endif // PASSWORDKEYPADVIEW_H
