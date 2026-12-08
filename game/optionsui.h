#ifndef OPTIONSUI_H
#define OPTIONSUI_H

#include "overlayui.h"

#include <QString>
#include <functional>

class QCheckBox;
class QLabel;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;

// 原作风格的“选项”与 SL（保存/读取游戏）叠层界面：
// 黑底白框 + 绿色标题，支持在选项页与保存/读取槽位页之间切换。
class OptionsOverlay : public OverlayContent
{
    Q_OBJECT
public:
    using RoomNameResolver = std::function<QString(const QString &roomId)>;

    explicit OptionsOverlay(RoomNameResolver roomNameResolver,
                            QWidget *parent = nullptr);

    void showMainPage();
    void showSavePage();
    void showLoadPage();

signals:
    void saveSlotRequested(const QString &path);
    void loadSlotRequested(const QString &path);
    void quitRequested();

protected:
    bool handleContentKey(QKeyEvent *evt) override;
    bool blocksSidebar() const override { return true; }
    int backdropOpacity() const override { return 90; }

private:
    enum class SlotMode { Save, Load };

    void rebuildSlotList(SlotMode mode);
    QString formatSlotLabel(const QString &title, const QString &path,
                            bool *existsOut = nullptr) const;

    RoomNameResolver m_roomNameResolver;
    QStackedWidget *m_stack = nullptr;
    QLabel *m_slotTitle = nullptr;
    QVBoxLayout *m_slotListLayout = nullptr;
    QCheckBox *m_sfxCheck = nullptr;
    QCheckBox *m_bgmCheck = nullptr;
    QCheckBox *m_tipsCheck = nullptr;
    SlotMode m_slotMode = SlotMode::Save;
};

#endif // OPTIONSUI_H
