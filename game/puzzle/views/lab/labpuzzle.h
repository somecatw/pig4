#ifndef LABPUZZLE_H
#define LABPUZZLE_H

#include "puzzle.h"
#include <QVector>

QVector<int> labInitialBoard();
QVector<int> labTargetBoard();

// 六楼北走廊的八数码华容道：需要先手持临时门禁卡打开，还原后刷卡解锁 6N_lab。
class LabPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit LabPuzzle(const PuzzleDef &def, MeshActor *sprite,
                       QObject *parent = nullptr);

    bool targetable() const override { return !m_solved; }
    QString promptText(const QString &) const override { return QStringLiteral("查看"); }
    QString debugStateText() const override;

    void interact(const QString &selectedItemId) override;
    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    QVector<int> m_board;
    bool m_readerOpen = false;
    bool m_solved = false;
    QString m_event;
    QString m_solvedText;

    void sendState(PuzzleView *view, bool solvedNow);
    bool moveTile(int index);
    bool isSolved() const;
};

QImage initialLabImage();
Puzzle *createLabPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // LABPUZZLE_H
