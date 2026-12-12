#ifndef DOUDIZHUPUZZLE_H
#define DOUDIZHUPUZZLE_H

#include "doudizhuart.h"
#include "puzzle.h"

class DoudizhuView;

// 办公室扑克牌机关：固定手牌的双人简化斗地主。
// 默认困难模式；难度齿轮要等 5F 北走廊齿轮机关解开（gearEvent）才可用。
class DoudizhuPuzzle : public Puzzle
{
    Q_OBJECT
public:
    DoudizhuPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent = nullptr);

    QString promptText(const QString &selectedItemId) const override;
    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    QString debugStateText() const override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    struct AiPlay
    {
        int count = 0;
        int indices[2] = {-1, -1};
    };

    void resetGame();
    bool handFull() const;
    bool gearUnlocked() const;
    Doudizhu::Snapshot snapshot() const;
    void pushState(DoudizhuView *view) const;

    void playerPlay(const QVector<int> &indices, DoudizhuView *view);
    void playerPass(DoudizhuView *view);
    void setDifficulty(bool hard, DoudizhuView *view);
    bool validatePlay(const QVector<int> &indices, int *rankOut) const;

    int aliveCount(const bool *alive, int count) const;
    int playerMax() const;
    int computerMax() const;
    int computerMaxIndex() const;
    int playerMin() const;
    int haveShuang(int index) const;

    AiPlay decideResponse(int playSize, int playRank) const;
    AiPlay decideLead() const;
    void applyAiPlay(const AiPlay &play);
    void setLastPlay(bool byPlayer, const QVector<int> &indices);
    void clearLastPlay();

    bool m_playerAlive[Doudizhu::PlayerCardCount] = {};
    bool m_computerAlive[Doudizhu::ComputerCardCount] = {};
    bool m_hasLastPlay = false;
    bool m_lastPlayByPlayer = false;
    int m_lastPlayCount = 0;
    int m_lastPlayIndices[2] = {-1, -1};
    bool m_aiPassed = false;
    bool m_hard = true;
    int m_result = 0;
    QString m_event;
    QString m_gearEvent;
    QString m_prompt;
};

#endif // DOUDIZHUPUZZLE_H
