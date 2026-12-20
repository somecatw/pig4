#ifndef STUDYPUZZLE_H
#define STUDYPUZZLE_H

#include "puzzle.h"

#include <QStringList>
#include <QVector>

// 书房门口密码器：
// 1. 上方正方形凹槽可放入四块彩色碎片（橙/蓝/粉/青），共 24 种排列，
//    正确顺序与五楼娱乐室（billard_words）的随机颜色顺序一致；
// 2. 下方 8 位数字（4 组 × 2 位，初始 24 00 00 00）输入 ZN 密码；
// 3. 碎片与数字都正确后，按下下方灰色确认键解锁。
class StudyPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit StudyPuzzle(const PuzzleDef &def, MeshActor *sprite,
                         QObject *parent = nullptr);

    QString promptText(const QString &) const override;
    bool holdsItem(const QString &itemId) const override
    {
        return !itemId.isEmpty() && m_slots.contains(itemId);
    }
    QString debugStateText() const override;

    // 生成并发布 ZN 密码（study_zn），同时订阅娱乐室的 billard_words 四色顺序。
    QString codeId() const override { return m_codeId; }
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;
    void bindDynamicCodes(const DynamicCodeRegistry *codes) override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    void sendState(PuzzleView *view);
    void applyBillardOrder(const QString &order);
    bool shardsCorrect() const;
    bool digitsCorrect() const;

    QStringList m_slots;
    QStringList m_expectedShards;
    QVector<int> m_digits;
    QString m_solution;
    QString m_codeId;
    QString m_event;
    QString m_solvedText;
    QString m_errorText;
    QString m_prompt;
    bool m_solved = false;
};

QImage initialStudyImage();
Puzzle *createStudyPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // STUDYPUZZLE_H
