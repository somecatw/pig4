#ifndef BILLARDPUZZLE_H
#define BILLARDPUZZLE_H

#include "puzzle.h"

#include <QStringList>

// 五楼娱乐室（台球室）密码器：四个单词 cyan/fire/pink/blue 纵向排列，
// 每局随机打乱四列顺序；点击任意字母短暂变红，目前仅作线索提示。
class BillardPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit BillardPuzzle(const PuzzleDef &def, MeshActor *sprite,
                           QObject *parent = nullptr);

    QString promptText(const QString &) const override { return m_prompt; }
    QString codeId() const override { return m_codeId; }
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    QStringList m_words;
    QString m_codeId;
    QString m_prompt;
};

QImage initialBillardImage();
Puzzle *createBillardPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // BILLARDPUZZLE_H
