#ifndef NEWSPUZZLE_H
#define NEWSPUZZLE_H

#include "newsart.h"
#include "puzzle.h"

class NewsView;

// 五楼北走廊齿轮机关（news）：按 N -> E -> W -> S 的顺序按下四个螺栓。
// N 的位置每局随机；按错后凑不齐，关闭重开即重置按压进度。
class NewsPuzzle : public Puzzle
{
    Q_OBJECT
public:
    NewsPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent = nullptr);

    QString promptText(const QString &selectedItemId) const override;
    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    QString debugStateText() const override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    void resetPresses();
    void press(int index, NewsView *view);
    void pushState(NewsView *view) const;
    QVector<int> pressedList() const;

    int m_north = 0;
    int m_pressOrder[News::BoltCount] = {};
    int m_pressCount = 0;
    bool m_solved = false;
    QString m_event;
    QString m_prompt;
};

#endif // NEWSPUZZLE_H
