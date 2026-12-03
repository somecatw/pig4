#ifndef POOLKEYPADPUZZLE_H
#define POOLKEYPADPUZZLE_H

#include "puzzle.h"

// 游泳池密码器的 puzzle 逻辑和外观都在 psw_pool 目录内，中央只保留
// createPoolKeypadPuzzle 工厂入口。密码正确后柜门滑开，露出临时门禁卡；
// 点击面板只上报通用 click，是否取卡由这里判断。
class PoolKeypadPuzzle : public KeypadPuzzle
{
    Q_OBJECT
public:
    using KeypadPuzzle::KeypadPuzzle;

    void applyWorldAppearance(MeshActor *sprite) override;

protected:
    PuzzleView *createKeypadView(QWidget *parent) override;
    void onKeypadSolved(PuzzleView *view) override;

private:
    bool m_unlocked = false;
    bool m_rewardTaken = false;

    void takeReward();
};

Puzzle *createPoolKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // POOLKEYPADPUZZLE_H
