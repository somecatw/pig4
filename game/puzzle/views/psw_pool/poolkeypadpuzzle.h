#ifndef POOLKEYPADPUZZLE_H
#define POOLKEYPADPUZZLE_H

#include "keypad/keypadpuzzle.h"

// 游泳池密码柜：密码正确后柜门向左滑开露出临时门禁卡，点击取走卡片后完成。
class PoolKeypadPuzzle : public KeypadPuzzle
{
    Q_OBJECT
public:
    explicit PoolKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite,
                              QObject *parent = nullptr);

    void applyWorldAppearance(MeshActor *sprite) override;
    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

protected:
    PuzzleView *createKeypadView(QWidget *parent) override;
    void onKeypadSolved(PuzzleView *view) override;

private:
    bool m_unlocked = false;
    bool m_rewardTaken = false;

    void takeReward();
};

QImage initialPoolKeypadImage();
Puzzle *createPoolKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // POOLKEYPADPUZZLE_H
