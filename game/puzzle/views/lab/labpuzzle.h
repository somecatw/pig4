#ifndef LABPUZZLE_H
#define LABPUZZLE_H

#include "puzzle.h"

#include <QVector>

QVector<int> labInitialBoard();
QVector<int> labTargetBoard();

// 六楼北走廊的八数码华容道。还原后柜门向上滑开，点击刷卡器消耗临时门禁卡
// 并发布 puzzle_6N_lab.solved。所有状态和规则都在 lab 模块内。
class LabPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit LabPuzzle(const PuzzleDef &def, MeshActor *sprite,
                       QObject *parent = nullptr);

    void applyWorldAppearance(MeshActor *sprite) override;

signals:
    void itemConsumed(const QString &id);

protected:
    PuzzleView *createView(QWidget *parent) override;

private:
    QVector<int> m_board;
    bool m_readerOpen = false;

    void sendState(PuzzleView *view, bool solvedNow);
    bool moveTile(int index);
    bool isSolved() const;
};

Puzzle *createLabPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // LABPUZZLE_H
