#ifndef MOONVIEW_H
#define MOONVIEW_H

#include "puzzleui.h"

class MoonPanel;

// 四楼西走廊月形凹槽的事件表：
//   out: place     { itemId }      把月亮积木拖进凹槽
//        increment { index }       点一下第 index 位数字，0→1→…→9→0
//        takeKey   { }             取走暗格里的 5 号钥匙
//        takeBattery { }           取走第二层的电池
//   in:  setState  { moonInserted, solved, keyTaken, secondOpen, batteryTaken, digits: QVariantList,
//                    code5: QString, moonItem: QString }
namespace MoonViewEvents
{
inline constexpr auto Place = "place";
inline constexpr auto Increment = "increment";
inline constexpr auto TakeKey = "takeKey";
inline constexpr auto TakeBattery = "takeBattery";
inline constexpr auto SecondOpen = "secondOpen";
inline constexpr auto BatteryTaken = "batteryTaken";
inline constexpr auto SetState = "setState";
inline constexpr auto ItemId = "itemId";
inline constexpr auto Index = "index";
inline constexpr auto Digits = "digits";
inline constexpr auto Code5 = "code5";
inline constexpr auto MoonInserted = "moonInserted";
inline constexpr auto Solved = "solved";
inline constexpr auto KeyTaken = "keyTaken";
inline constexpr auto MoonItem = "moonItem";
} // namespace MoonViewEvents

// 六位数字板 + 暗格的 2D 操作界面。视图不认识 puzzle，只发语义事件；
// 破解过程按项目约定不显示任何文字，全部靠板子的滑动反馈。
class MoonPuzzleView : public PuzzleView
{
    Q_OBJECT
public:
    explicit MoonPuzzleView(QWidget *parent = nullptr);

    // 数字键 1~6 分别让对应的一位 +1，仅用于键盘/调试测试。
    void activateKey(int number) override;

    QWidget *appearanceWidget() const override;

public slots:
    void applyEvent(const PuzzleViewEvent &event) override;

private:
    MoonPanel *m_panel = nullptr;
    bool m_receivedState = false;
};

#endif // MOONVIEW_H
