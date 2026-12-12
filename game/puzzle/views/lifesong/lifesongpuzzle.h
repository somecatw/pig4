#ifndef LIFESONGPUZZLE_H
#define LIFESONGPUZZLE_H

#include "puzzle.h"
#include <QVector>

// 生命之歌机关：上方两个三角形槽必须粉色在上、橙色在下，下方四位密码是 2041。
// 解开后仍允许重新打开界面取回碎片。
class LifesongPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit LifesongPuzzle(const PuzzleDef &def, MeshActor *sprite,
                            QObject *parent = nullptr);

    QString promptText(const QString &) const override { return QStringLiteral("查看"); }
    bool holdsItem(const QString &itemId) const override
    {
        return !itemId.isEmpty()
            && (m_topShard == itemId || m_bottomShard == itemId);
    }
    QString debugStateText() const override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    QString m_topShard;
    QString m_bottomShard;
    QVector<int> m_digits = QVector<int>(4, 0);
    QString m_solution;
    QString m_event;
    QString m_solvedText;
    bool m_solved = false;

    void sendState(PuzzleView *view);
    void checkSolved();
    bool codeCorrect() const;
};

QImage initialLifesongImage();
Puzzle *createLifesongPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // LIFESONGPUZZLE_H
