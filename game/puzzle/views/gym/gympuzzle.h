#ifndef GYMPUZZLE_H
#define GYMPUZZLE_H

#include "puzzle.h"

#include <QVector>

// 六楼健身室到六楼西走廊门旁的 3×3 幻方机关：
// 5 个白色数字位置固定（索引 0,1,4,7,8），每局随机生成 1..9 各出现
// 一次的标准 3×3 幻方；4 个绿色数字可点击递增（1..9），使横、竖、斜
// 每排之和均相等即可解锁。
class GymPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit GymPuzzle(const PuzzleDef &def, MeshActor *sprite,
                       QObject *parent = nullptr);

    bool targetable() const override { return !m_solved; }
    QString promptText(const QString &) const override { return m_prompt; }
    QString debugStateText() const override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    void sendBoard(PuzzleView *view);
    bool isMagicSquare() const;

    QVector<int> m_board;
    QString m_event;
    QString m_solvedText;
    QString m_prompt;
    bool m_solved = false;
};

QImage initialGymImage();
Puzzle *createGymPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // GYMPUZZLE_H
