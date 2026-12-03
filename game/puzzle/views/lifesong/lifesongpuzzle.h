#ifndef LIFESONGPUZZLE_H
#define LIFESONGPUZZLE_H

#include "puzzle.h"

#include <QImage>
#include <QVector>

// 生命之歌机关的全部规则都在这个模块里：上方两个三角形槽必须粉色在上、
// 橙色在下，下方四位密码是 2041（solution 由 manifest 提供）。
// 放入/取出的碎片通过 itemConsumed/itemReturned 交给 MainWindow 处理背包。
class LifesongPuzzle : public Puzzle
{
    Q_OBJECT
public:
    using Puzzle::Puzzle;

    void applyWorldAppearance(MeshActor *sprite) override;
    bool allowsPostSolveInteraction() const override { return true; }

signals:
    void itemConsumed(const QString &id);
    void itemReturned(const QString &id, const QString &name, const QImage &icon);

protected:
    PuzzleView *createView(QWidget *parent) override;

private:
    QString m_topShard;
    QString m_bottomShard;
    QVector<int> m_digits = QVector<int>(4, 0);

    void sendState(PuzzleView *view);
    void checkSolved();
    bool codeCorrect() const;
};

Puzzle *createLifesongPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // LIFESONGPUZZLE_H
