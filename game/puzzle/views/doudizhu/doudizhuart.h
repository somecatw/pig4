#ifndef DOUDIZHUART_H
#define DOUDIZHUART_H

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QVector>

// 办公室扑克牌机关：绿台面、双方固定手牌、单张/对子出牌。
// 3D 世界 sprite 和全屏视图共用同一张 746x430 的台面图。
namespace Doudizhu {

constexpr int PlayerCardCount = 10;
constexpr int ComputerCardCount = 3;
constexpr int CanvasWidth = 746;
constexpr int CanvasHeight = 430;

// 固定牌序（与素材一一对应）：
// 玩家：3♠ 5♥5♠ 7♥7♠ 9♥9♠ J♥J♠ K♥
// 电脑：8♠ Q♦Q♠
inline constexpr int PlayerRanks[PlayerCardCount] = {3, 5, 5, 7, 7, 9, 9, 11, 11, 13};
inline constexpr int ComputerRanks[ComputerCardCount] = {8, 12, 12};

// 一局的可显示/可保存状态。result: 0 进行中, 1 玩家胜, 2 电脑胜。
struct Snapshot
{
    bool playerAlive[PlayerCardCount] = {};
    bool computerAlive[ComputerCardCount] = {};
    bool hasLastPlay = false;
    bool lastPlayByPlayer = false;
    int lastPlayCount = 0;
    int lastPlayIndices[2] = {-1, -1};
    bool responding = false; // 桌面上有电脑的牌，玩家需要跟牌
    int activeSize = 0;
    int activeRank = 0;
    bool aiPassed = false;
    bool gearUnlocked = false;
    bool hard = true;
    int result = 0;
};

QImage tableImage(const Snapshot &state, const QVector<int> &selection);

// 新开一局的初始状态（双方满手牌，默认困难模式）。
Snapshot initialState();

// 当前选牌是否能出（跟牌时必须同牌型且更大）。
bool selectionBeats(const Snapshot &state, const QVector<int> &selection);

int playerRank(int index);
int computerRank(int index);

QPoint playerCardPos(int index, bool selected);
QPoint computerCardPos(int index);
QRect lastPlayRect(int index, int count); // index 0/1
QRect playButtonRect();
QRect passButtonRect();
QRect gearRect();
QRect difficultyEasyRect();
QRect difficultyHardRect();

} // namespace Doudizhu

#endif // DOUDIZHUART_H
